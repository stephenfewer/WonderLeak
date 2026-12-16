title:      Integration - Application Programming Interface
desc:       WonderLeak Help
date:       2026/12/16
version:    1.5.0
template:   document
nav:        Integration __5__>Application Programming Interface __2__

The WonderLeak application programming interface (API) is available to C and C++ projects. Include `include\WonderLeakAPI.h` from the directory where you installed or unpacked WonderLeak.

When a target application is profiled by WonderLeak, a DLL `WonderLeakHook64.dll` for 64-bit (x64) targets or `WonderLeakHook32.dll` for 32-bit (x86) targets is loaded into the target process. This DLL performs the profiling and exposes the API to the target application. An environment variable `WONDERLEAK=1` will be defined for an application being profiled by WonderLeak.

### WonderLeakAPI_Snapshot

Take a snapshot of live allocations in the current process. The default
arguments shown below are available in C++ only. In C, pass both arguments.
For example, `WonderLeakAPI_Snapshot(NULL, WONDERLEAK_TID_ANY);` captures all
threads without specifying a name.

```cpp
int WonderLeakAPI_SnapshotW(
	const wchar_t* name = NULL,
	DWORD tid = WONDERLEAK_TID_ANY
);

int WonderLeakAPI_SnapshotA(
	const char* name = NULL,
	DWORD tid = WONDERLEAK_TID_ANY
);

#if defined(UNICODE) || defined(_UNICODE)
#define WonderLeakAPI_Snapshot  WonderLeakAPI_SnapshotW
#else
#define WonderLeakAPI_Snapshot  WonderLeakAPI_SnapshotA
#endif
```

##### Parameters

name
:	The name of the snapshot. Pass `NULL` to let WonderLeak name it.

tid
:	The thread whose allocations to capture. Use `WONDERLEAK_TID_CURRENT` (0) for the calling thread or `WONDERLEAK_TID_ANY` (-1) for all threads.

##### Return value

The return value will be `WONDERLEAK_API_SUCCESS` (0) upon success or `WONDERLEAK_API_FAILURE` (-1) upon failure.

### WonderLeakAPI_SetThreadName

Associate a display name with a thread. Only C++ callers can omit `tid`.
In C, use `WonderLeakAPI_SetThreadNameA("Worker", WONDERLEAK_TID_CURRENT);`
to name the calling thread.

```cpp
int WonderLeakAPI_SetThreadNameW(
	const wchar_t* name,
	DWORD tid = WONDERLEAK_TID_CURRENT
);

int WonderLeakAPI_SetThreadNameA(
	const char* name, 
	DWORD tid = WONDERLEAK_TID_CURRENT
);

#if defined(UNICODE) || defined(_UNICODE)
#define WonderLeakAPI_SetThreadName  WonderLeakAPI_SetThreadNameW
#else
#define WonderLeakAPI_SetThreadName  WonderLeakAPI_SetThreadNameA
#endif
```

##### Parameters

name
:	A name for the thread.

tid
:	The thread ID to name, or `WONDERLEAK_TID_CURRENT` (0) for the calling thread.

##### Return value

The return value will be `WONDERLEAK_API_SUCCESS` (0) upon success or `WONDERLEAK_API_FAILURE` (-1) upon failure.

### WonderLeakAPI_IgnoreHeapAllocation

Tag a heap allocation as ignore. The allocation will still be recorded by WonderLeak but it will now have the 'ignore' hint associated with it. This allows filter rules to include or exclude such allocations.

```c
int WonderLeakAPI_IgnoreHeapAllocation(
	void* ptr
);
```

##### Parameters

ptr
:	The pointer to the allocated heap chunk as returned by any heap allocator that supports being profiled.

##### Return value

The return value will be `WONDERLEAK_API_SUCCESS` (0) upon success or `WONDERLEAK_API_FAILURE` (-1) upon failure.

### WonderLeakAPI_UserHeapCreate

Create a new heap which can service allocations via `WonderLeakAPI_UserHeapAllocate`, `WonderLeakAPI_UserHeapReAllocate`, `WonderLeakAPI_UserHeapFree` and `WonderLeakAPI_UserHeapSize`. All serviced allocations are traced by WonderLeak. User heaps allow a developer to support tracing allocations for custom allocators that may not be supported by WonderLeak. All allocations can be serviced by the above functions when WonderLeak is profiling. A custom heap name will help identify these allocations when reviewing the profiled snapshots.

```c
userheap_id WonderLeakAPI_UserHeapCreateW(
	const wchar_t* name
);

userheap_id WonderLeakAPI_UserHeapCreateA(
	const char* name
);

#if defined(UNICODE) || defined(_UNICODE)
#define WonderLeakAPI_UserHeapCreate  WonderLeakAPI_UserHeapCreateW
#else
#define WonderLeakAPI_UserHeapCreate  WonderLeakAPI_UserHeapCreateA
#endif
```

##### Parameters

name
:	A name for this heap to identify it within WonderLeak

##### Return value

On success, the return value will be a unique `userheap_id` value for this heap. On failure, the return value will be 0.

### WonderLeakAPI_UserHeapAllocate

Allocate a chunk of memory from a user heap. This allocation will be traced by WonderLeak.

```c
void* WonderLeakAPI_UserHeapAllocate(
	userheap_id id, 
	size_t sz
);
```

##### Parameters

id
:	The unique `userheap_id` for the heap which will service the allocation.

sz
:	The size in bytes of the chunk to allocate.

##### Return value

On success a pointer to the allocated chunk will be returned. On failure a value of 0 will be returned.

### WonderLeakAPI_UserHeapReAllocate

Reallocates a chunk of memory from a user heap previously allocated via `WonderLeakAPI_UserHeapAllocate` or `WonderLeakAPI_UserHeapReAllocate`.

```c
void* WonderLeakAPI_UserHeapReAllocate(
	userheap_id id, 
	void* ptr,
	size_t sz
);
```

##### Parameters

id
:	The unique `userheap_id` for the heap which will service the reallocation.

ptr
:	The pointer to a previously allocated chunk.

sz
:	The size in bytes to reallocate the chunk.

##### Return value

On success a pointer to the reallocated chunk will be returned. On failure a value of 0 will be returned.

### WonderLeakAPI_UserHeapFree

Frees a chunk of memory from a user heap.

```c
void WonderLeakAPI_UserHeapFree(
	userheap_id id, 
	void* ptr
);
```

##### Parameters

id
:	The unique `userheap_id` for the heap which will service the free.

ptr
:	A pointer to an allocated chunk.

##### Return value

None.

### WonderLeakAPI_UserHeapSize

Query a user heap for the size of an allocated chunk.

```c
size_t WonderLeakAPI_UserHeapSize(
	userheap_id id, 
	void* ptr
);
```

##### Parameters

id
:	The unique `userheap_id` for the heap which allocated the chunk.

ptr
:	A pointer to an allocated chunk.

##### Return value

On success the size in bytes of the allocated chunk. On failure a value of -1 will be returned.

### WonderLeakAPI_UserHandlesCreate

Unlike a heap allocation which makes available a linear sequence of bytes, a handle allocation is a unique ID to an associated resource. WonderLeak exposes several functions to profile resource allocations within your application which are encapsulated by handles. To profile a handle allocation you must first create a `userhandles_id` for the group of handles you wish to profile. Once created you can record allocating and freeing handles to and from this group. 

```c
userhandles_id WonderLeakAPI_UserHandlesCreateW(
	const wchar_t* name
);

userhandles_id WonderLeakAPI_UserHandlesCreateA(
	const char* name
);

#if defined(UNICODE) || defined(_UNICODE)
#define WonderLeakAPI_UserHandlesCreate  WonderLeakAPI_UserHandlesCreateW
#else
#define WonderLeakAPI_UserHandlesCreate  WonderLeakAPI_UserHandlesCreateA
#endif
```

##### Parameters

name
:	A name for this handle group to identify it within WonderLeak.

##### Return value

On success, the function returns a unique `userhandles_id` for the group. Zero is a valid ID. On failure, it returns `SIZE_MAX`. The group lasts for the lifetime of the process. Call `WonderLeakAPI_UserHandlesFree` when you release each handle in the group.

### WonderLeakAPI_UserHandlesAllocate

Record the allocation of a handle to a handle group.

```c
void WonderLeakAPI_UserHandlesAllocate(
	userhandles_id id, 
	void* handle
);
```

##### Parameters

id
:	A unique `userhandles_id` for a handle group.

handle
:	The handle value you wish to allocate to this handle group.

##### Return value

None.

### WonderLeakAPI_UserHandlesFree

Record the freeing of a handle from a handle group.

```c
void WonderLeakAPI_UserHandlesFree(
	userhandles_id id, 
	void* handle
)
```

##### Parameters

id
:	A unique `userhandles_id` for a handle group.

handle
:	The handle value you wish to free from this handle group.

##### Return value

None.

