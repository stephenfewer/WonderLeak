title:      Application - New session
desc:       WonderLeak Help
date:       2026/12/16
version:    1.5.0
template:   document
nav:        Application __4__>New session __1__

#### Target Application

Before creating a new session you must specify the details of target application you want to profile.

![](new_session1.png ""){: .noborder}

* **Application Path** - This is the path to the target application's main executable.
* **Command Line** - The command line arguments to pass to the target application process.
* **Working Directory** - The initial working directory for the target application process. If left blank the initial working directory will be the current working directory of the WonderLeakGUI.exe process (which is typically the installation folder of the WonderLeak application).
* **Environment variables** - An optional semi colon separated list of environment variables to pass to the target application process. Any environment variables provided will be merged with the current set of system environment variables. An environment variable must be in the form `NAME=VALUE`.

#### Profiling Groups

You can configure which profiling groups to enable for the new session. A profiling group identifies what type of allocations to record during a profiling session. By default all groups are enabled.

![](new_session2.png ""){: .noborder}

* **Windows Heap** - WonderLeak supports profiling heap allocations from the following families of Windows allocators which are serviced by the Windows heap:
	* Microsoft Visual Studio Common Runtime malloc and new
	* RtlAllocateHeap
	* HeapAlloc
	* LocalAlloc
	* GlobalAlloc
	* CoTaskMemAlloc
	* SysAllocString
	* SafeArrayCreate
* **Windows Handle** - WonderLeak supports profiling handle allocations for the following Windows kernel objects:
	* ALPC Port
	* DebugObject
	* Directory
	* Event
	* File
	* IoCompletion
	* Job
	* Key
	* KeyedEvent
	* Mutant
	* Partition
	* Process
	* Profile
	* RegistryTransaction
	* Section
	* Semaphore
	* Session
	* SymbolicLink
	* Thread
	* Timer
	* TmEn (Transaction Manager Enlistment)
	* TmRm (Transaction Manager Resource Manager)
	* TmTm (Transaction Manager)
	* TmTx (Transaction Manager Transaction)
	* Token
	* TpWorkerFactory (Thread Pool Worker Factory)
	* WaitCompletionPacket
* **Windows Critical Section**
* **Windows Thread Local Storage**
* **Windows Fiber Local Storage**
* **Borland Heap** - All allocations serviced by the Borland Memory Manager (borlndmm.dll), typically used by applications developed with Delphi or C++ Builder.
* **User Heap/Handle Types (API)** - WonderLeak exposes an [API](../integration/api.md) to assist in the profiling of custom user heap or handle allocations which are not covered by the above groups.

#### Options

Saved sessions can contain the command line, environment overrides, file
paths and bytes from live heap allocations. To omit the allocation contents,
set **Record allocation data max size** to 0 before profiling. Arguments,
environment overrides and paths can still appear in the session.
{: .info}

![](new_session3.png ""){: .noborder}

* **Snapshot on termination** - When the application terminates WonderLeak can generate a [snapshot](snapshot.md) to record all allocations that are still live in the process at termination.
* **Tag as ignore, all allocations that occur during DLL load** - WonderLeak can automatically tag as ignore, all allocations that are generated when the target process loads a module. In certain scenarios it may be useful to ignore allocations that occur during DLL initialization. This option is not enabled by default.
* **Call stack max depth** - The maximum number of entries to record in a [call stack](call_stack.md). Set it to 0 to disable recording or to 1 to record only the allocator frame.
* **Record allocation data max size** - The maximum amount of bytes to capture from a heap chunk that is live when a snapshot is created. An upper limit of 256 bytes is imposed. Any bytes captured are displayed in the [memory window](memory.md) when the allocation is selected.
