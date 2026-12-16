#include "../Common/pch.h"
#include "hook.h"
#include "trace.h"
#include "trace_helpers.h"
#include "../Common/IPCClient.h"
#include "winternal.h"

// The low 2 bits in a HANDLE are available for user mode to tag, and are ignored by the kernel.
#define HANDLE_TAGBITS_MASK			3

#define HANDLE_ALLOCATION_SZ		0

// XXX handle: EtwRegistration
// EtwNotificationRegister -> NtTraceControl( 15
// EtwNotificationUnregister -> NtClose()
// EtwEventRegister -> EtwNotificationRegister -> NtTraceControl( 15
// EtwEventUnregister -> EtwNotificationUnregister -> NtClose()

/*
// All discoverable object type names from ntoskrnl!ObCreateObjectType and ntoskrnl!ObCreateObjectTypeEx (10.0.19042.985).
// Not all are exposed to user space through ntdll.dll.
	ALPC Port
	ActivationObject
	ActivityReference
	Adapter
	Callback
	Composition
	Controller
	CoreMessaging
	CoverageSampler
	DebugObject
	Desktop
	Device
	Directory
	DmaAdapter
	Driver
	EnergyTracker
	EtwConsumer
	EtwRegistration
	EtwSessionDemuxEntry
	Event
	File
	IRTimer
	IoCompletion
	IoCompletionReserve
	Job
	Key
	KeyedEvent
	Mutant
	Partition
	PowerRequest
	Process
	Profile
	PsSiloContextNonPaged
	PsSiloContextPaged
	RawInputManager
	RegistryTransaction
	Section
	Semaphore
	Session
	SymbolicLink
	Terminal
	TerminalEventQueue
	Thread
	Timer
	Token
	TpWorkerFactory
	Type
	UserApcReserve
	VRegConfigurationContext
	WaitCompletionPacket
	WindowStation
	WmiGuid

	TmTm // TmTransactionManagerObjectType (tm.sys)
	TmTx // TmTransactionObjectType (tm.sys)
	TmEn // TmEnlistmentObjectType (tm.sys)
	TmRm // TmResourceManagerObjectType (tm.sys)
*/

enum HandleType {
	htBEGIN = 0,
	htALPCPort = htBEGIN,
	htDebugObject,
	htDirectory,
	htEvent,
	htFile,
	htIoCompletion,
	htJob,
	htKey,
	htKeyedEvent,
	htMutant,
	htPartition,
	htProcess,
	htProfile,
	htRegistryTransaction,
	htSection,
	htSemaphore,
	htSession,
	htSymbolicLink,
	htThread,
	htTimer,
	htTmEn,
	htTmRm,
	htTmTm,
	htTmTx,
	htToken,
	htTpWorkerFactory,
	htWaitCompletionPacket,
	htMAX,
	htInvalid = -1
};

template<bool is_refcounted, typename T>
class WinHandleTrace : public BasicHandleTrace<is_refcounted, T>
{
public:

	WinHandleTrace(HandleType _type, const wchar_t* _name) : BasicHandleTrace<is_refcounted, T>(), type(_type), name(_name), name_length(wcslen(_name) * sizeof(wchar_t)) { }

	virtual ~WinHandleTrace(void) = default;

	HandleType getHandleType(void) {
		return this->type;
	}

	const wchar_t* getHandleName(void) {
		return this->name;
	}

	const size_t getHandleNameByteLength(void) {
		return this->name_length;
	}

protected:

	HandleType type;

	const wchar_t* name;

	const size_t name_length;
};

#define WHT(NAME)			WinHandleTrace<true, HANDLE>(HandleType::ht##NAME, L#NAME)
#define WHT2(NAME,STR)		WinHandleTrace<true, HANDLE>(HandleType::ht##NAME, _T(STR))

WinHandleTrace<true, HANDLE> winhandle_traces[HandleType::htMAX] = {
	WHT2(ALPCPort, "ALPC Port"),
	WHT(DebugObject),
	WHT(Directory),
	WHT(Event),
	WHT(File),
	WHT(IoCompletion),
	WHT(Job),
	WHT(Key),
	WHT(KeyedEvent),
	WHT(Mutant),
	WHT(Partition),
	WHT(Process),
	WHT(Profile),
	WHT(RegistryTransaction),
	WHT(Section),
	WHT(Semaphore),
	WHT(Session),
	WHT(SymbolicLink),
	WHT(Thread),
	WHT(Timer),
	WHT(TmEn),
	WHT(TmRm),
	WHT(TmTm),
	WHT(TmTx),
	WHT(Token),
	WHT(TpWorkerFactory),
	WHT(WaitCompletionPacket)
};

NTQUERYOBJECT pNtQueryObject = nullptr;

bool winhandle_init(void)
{
	auto success = false;

	do
	{
#ifdef _DEBUG
		// check the traces are at their expected index in the array...
		for (size_t i = HandleType::htBEGIN; i < HandleType::htMAX; i++) {
			DEBUGBREAK_ASSERT(winhandle_traces[i].getHandleType() == static_cast<HandleType>(i));
		}
#endif
		auto ntdll = GetModuleHandleW(L"ntdll");
		if (ntdll == NULL) {
			break;
		}

		// Note: Available since Windows 2000.
		pNtQueryObject = (NTQUERYOBJECT)GetProcAddress(ntdll, "NtQueryObject");
		if (pNtQueryObject == nullptr) {
			break;
		}

		success = true;

	} while (0);

	return success;
}

#define DF_DETOUR_HANDLE1(RETURN_TYPE, CC, NAME, PARAMS_DECL, PARAMS, HANDLE1_PARAM_NAME, HANDLE1_PARAM_TYPE) \
typedef RETURN_TYPE(CC* Ptr_##NAME)PARAMS_DECL; \
Ptr_##NAME Thunk_##NAME = nullptr; \
Ptr_##NAME Orig_##NAME = nullptr; \
RETURN_TYPE CC Hook_##NAME PARAMS_DECL \
{ \
	auto res = Thunk_##NAME PARAMS; \
	if( NT_SUCCESS(res) ) \
	{ \
		if(HANDLE1_PARAM_NAME != nullptr) \
		{ \
			auto handle1 = *HANDLE1_PARAM_NAME; \
			if ((handle1 != NULL) && (handle1 != INVALID_HANDLE_VALUE)) { \
				DEBUGBREAK_ASSERT(((ULONG_PTR)handle1 & HANDLE_TAGBITS_MASK) == 0); \
				winhandle_traces[HANDLE1_PARAM_TYPE].allocate(handle1, HANDLE_ALLOCATION_SZ, 0, Orig_##NAME); \
			} \
		} \
	} \
	return res; \
} 

#define DF_DETOUR_HANDLE2(RETURN_TYPE, CC, NAME, PARAMS_DECL, PARAMS, HANDLE1_PARAM_NAME, HANDLE1_PARAM_TYPE, HANDLE2_PARAM_NAME, HANDLE2_PARAM_TYPE) \
typedef RETURN_TYPE(CC* Ptr_##NAME)PARAMS_DECL; \
Ptr_##NAME Thunk_##NAME = nullptr; \
Ptr_##NAME Orig_##NAME = nullptr; \
RETURN_TYPE CC Hook_##NAME PARAMS_DECL \
{ \
	auto res = Thunk_##NAME PARAMS; \
	if( NT_SUCCESS(res) ) \
	{ \
		if(HANDLE1_PARAM_NAME != nullptr) \
		{ \
			auto handle1 = *HANDLE1_PARAM_NAME; \
			if ((handle1 != NULL) && (handle1 != INVALID_HANDLE_VALUE)) { \
				DEBUGBREAK_ASSERT(((ULONG_PTR)handle1 & HANDLE_TAGBITS_MASK) == 0); \
				winhandle_traces[HANDLE1_PARAM_TYPE].allocate(handle1, HANDLE_ALLOCATION_SZ, 0, Orig_##NAME); \
			} \
		} \
		if(HANDLE2_PARAM_NAME != nullptr) \
		{ \
			auto handle2 = *HANDLE2_PARAM_NAME; \
			if ((handle2 != NULL) && (handle2 != INVALID_HANDLE_VALUE)) { \
				DEBUGBREAK_ASSERT(((ULONG_PTR)handle2 & HANDLE_TAGBITS_MASK) == 0); \
				winhandle_traces[HANDLE2_PARAM_TYPE].allocate(handle2, HANDLE_ALLOCATION_SZ, 0, Orig_##NAME); \
			} \
		} \
	} \
	return res; \
} 

HandleType winhandle_get_type(HANDLE handle)
{
	HandleType type = HandleType::htInvalid;

	// Fit the type information and usual type names without allocating on close.
	alignas(PUBLIC_OBJECT_TYPE_INFORMATION) uint8_t buffer[sizeof(PUBLIC_OBJECT_TYPE_INFORMATION) + 64 * sizeof(wchar_t)] = { 0 };

	void* type_buffer = &buffer;

	do
	{
		if ((handle == NULL) || (handle == INVALID_HANDLE_VALUE)) {
			break;
		}

		ULONG length = 0;

		auto res = pNtQueryObject(handle, ObjectTypeInformation, type_buffer, sizeof(buffer), &length);

		if (res == STATUS_INFO_LENGTH_MISMATCH)
		{
			type_buffer = HeapAlloc(profiler_heap, HEAP_ZERO_MEMORY, length);

			if (type_buffer != nullptr) {
				res = pNtQueryObject(handle, ObjectTypeInformation, type_buffer, length, &length);
			}
		}

		if (!NT_SUCCESS(res)) {
			break;
		}

		const auto type_info = (PUBLIC_OBJECT_TYPE_INFORMATION*)type_buffer;

		for (size_t i = HandleType::htBEGIN; i < HandleType::htMAX; i++)
		{
			if (winhandle_traces[i].getHandleNameByteLength() != type_info->TypeName.Length) {
				continue;
			}

			if (wcsncmp(type_info->TypeName.Buffer, winhandle_traces[i].getHandleName(), type_info->TypeName.Length / sizeof(wchar_t)) == 0)
			{
				type = static_cast<HandleType>(i);
				break;
			}
		}

//#ifdef _DEBUG
//		if (type == HandleType::htInvalid) {
//			debug_wprintf(L"DEBUG: HandleType::htInvalid -> %s\n", std::wstring(type_info->TypeName.Buffer, type_info->TypeName.Length).c_str());
//		}
//#endif

	} while (0);

	if ((type_buffer != &buffer) && (type_buffer != nullptr)) {
		HeapFree(profiler_heap, 0, type_buffer);
	}

	return type;
}

// We dont want the optimizer to omit frame pointers in functions that will be present in our call stack traces.
BEGIN_NO_FPO

//
// ntdll!NtClose
//


DF_DETOUR(NTSTATUS, NTAPI, NtClose, (HANDLE Handle))
{
	HandleType type = winhandle_get_type(Handle);
	// we can alloc a handle 0xE8 but close the handle as 0xE1 (note the +2 which happend in user mode code)
	// what does +2 mean,
	// seen in registry Key handles, does it apply to all.

	// we we close a different value, we see it as a leak when its not.

	auto res = Thunk_NtClose(Handle);

	do
	{
		if (res != STATUS_SUCCESS) {
			break;
		}

		if ((Handle == NULL) || (Handle == INVALID_HANDLE_VALUE)) {
			break;
		}

		if (type == HandleType::htInvalid) {
			break;
		}

		// Clear the tag bits as the user code may have set these, but the kernel will have 
		// clear then during allocation, so we will have allocated the Handle value with
		// these bits cleared.

		winhandle_traces[type].free(
			(HANDLE)(((ULONG_PTR)Handle) & ~HANDLE_TAGBITS_MASK), 
			HANDLE_ALLOCATION_SZ
		);

	} while (0);

	return res;
}

//
// ntdll!NtDuplicateObject
//

DF_DETOUR(NTSTATUS, NTAPI, NtDuplicateObject, (HANDLE SourceProcessHandle, HANDLE SourceHandle, HANDLE TargetProcessHandle, PHANDLE TargetHandle, ACCESS_MASK DesiredAccess, ULONG HandleAttributes, ULONG Options))
{
	auto source_type = HandleType::htInvalid;

	do
	{
		if ((SourceHandle == NULL) || (SourceHandle == INVALID_HANDLE_VALUE)) {
			break;
		}

		if ((Options & DUPLICATE_CLOSE_SOURCE) != DUPLICATE_CLOSE_SOURCE) {
			break;
		}

		if (GetProcessId(SourceProcessHandle) != GetCurrentProcessId()) {
			break;
		}

		source_type = winhandle_get_type(SourceHandle);

	} while (0);
	
	auto res = Thunk_NtDuplicateObject(SourceProcessHandle, SourceHandle, TargetProcessHandle, TargetHandle, DesiredAccess, HandleAttributes, Options);

	if (res == STATUS_SUCCESS)
	{
		if (source_type != HandleType::htInvalid) 
		{
			winhandle_traces[source_type].free(
				(HANDLE)(((ULONG_PTR)SourceHandle) & ~HANDLE_TAGBITS_MASK),
				HANDLE_ALLOCATION_SZ
			);
		}

		do
		{
			if (TargetHandle == nullptr) {
				break;
			}

			if (TargetProcessHandle == NULL) {
				break;
			}

			if (GetProcessId(TargetProcessHandle) != GetCurrentProcessId()) {
				break;
			}

			auto Handle = *TargetHandle;

			if ((Handle == NULL) || (Handle == INVALID_HANDLE_VALUE)) {
				break;
			}

			auto type = winhandle_get_type(Handle);

			if (type == HandleType::htInvalid) {
				break;
			}

			// we dont expect the tag bits to be set by the kernel.
			DEBUGBREAK_ASSERT(((ULONG_PTR)Handle & HANDLE_TAGBITS_MASK) == 0);

			winhandle_traces[type].allocate(Handle, HANDLE_ALLOCATION_SZ, 0, Orig_NtDuplicateObject);

		} while (0);
	}

	return res;
}

//
// ntdll!NtLoadKeyEx 
//

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtLoadKey3,
	(POBJECT_ATTRIBUTES DestinationName, POBJECT_ATTRIBUTES FileName, ULONG Flags, VOID* LoadArguments, ULONG LoadArgumentCount, ACCESS_MASK DesiredAccess, PHANDLE KeyHandle, VOID* Unused),
	(DestinationName, FileName, Flags, LoadArguments, LoadArgumentCount, DesiredAccess, KeyHandle, Unused),
	KeyHandle,
	htKey
)

// NtLoadKeyEx (Used by RegLoadAppKeyW) is not documented by Microsoft. Searching online we get a decl 
// with 4 params, but on Win10 we see 4 extra params with param 7 being a PHANDLE that returns a handle
// value. We see a decls that matches what we see here:
// https://github.com/codehz/winsilo/blob/fa411293545494909835603df46cef302dd39723/NtApiDotNet/NtKeyNative.cs#L358
DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtLoadKeyEx,
	(POBJECT_ATTRIBUTES DestinationName, POBJECT_ATTRIBUTES FileName, ULONG Flags, HANDLE TrustKeyHandle, HANDLE EventHandle, ACCESS_MASK DesiredAccess, PHANDLE KeyHandle, VOID* Unused),
	(DestinationName, FileName, Flags, TrustKeyHandle, EventHandle, DesiredAccess, KeyHandle, Unused),
	KeyHandle,
	htKey
)

//
// ntdll!NtOpen*
//

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenDirectoryObject,
	(PHANDLE DirectoryHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(DirectoryHandle, DesiredAccess, ObjectAttributes),
	DirectoryHandle,
	htDirectory
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenEnlistment,
	(PHANDLE EnlistmentHandle, ACCESS_MASK DesiredAccess, HANDLE ResourceManagerHandle, LPGUID EnlistmentGuid, POBJECT_ATTRIBUTES ObjectAttributes),
	(EnlistmentHandle, DesiredAccess, ResourceManagerHandle, EnlistmentGuid, ObjectAttributes),
	EnlistmentHandle,
	htTmEn
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenEvent,
	(PHANDLE EventHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(EventHandle, DesiredAccess, ObjectAttributes),
	EventHandle,
	htEvent
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenEventPair,
	(PHANDLE EventPairHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(EventPairHandle, DesiredAccess, ObjectAttributes),
	EventPairHandle,
	htEvent
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenFile,
	(PHANDLE FileHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PIO_STATUS_BLOCK IoStatusBlock, ULONG ShareAccess, ULONG OpenOptions),
	(FileHandle, DesiredAccess, ObjectAttributes, IoStatusBlock, ShareAccess, OpenOptions),
	FileHandle,
	htFile
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenIoCompletion,
	(PHANDLE IoCompletionHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(IoCompletionHandle, DesiredAccess, ObjectAttributes),
	IoCompletionHandle,
	htIoCompletion
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenJobObject,
	(PHANDLE JobHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(JobHandle, DesiredAccess, ObjectAttributes),
	JobHandle,
	htJob
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenKey,
	(PHANDLE KeyHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(KeyHandle, DesiredAccess, ObjectAttributes),
	KeyHandle,
	htKey
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenKeyEx,
	(PHANDLE KeyHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG OpenOptions),
	(KeyHandle, DesiredAccess, ObjectAttributes, OpenOptions),
	KeyHandle,
	htKey
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenKeyTransacted,
	(PHANDLE KeyHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, HANDLE TransactionHandle),
	(KeyHandle, DesiredAccess, ObjectAttributes, TransactionHandle),
	KeyHandle,
	htKey
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenKeyTransactedEx,
	(PHANDLE KeyHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG OpenOptions, HANDLE TransactionHandle),
	(KeyHandle, DesiredAccess, ObjectAttributes, OpenOptions, TransactionHandle),
	KeyHandle,
	htKey
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenKeyedEvent,
	(PHANDLE KeyedEventHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(KeyedEventHandle, DesiredAccess, ObjectAttributes),
	KeyedEventHandle,
	htKeyedEvent
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenMutant,
	(PHANDLE MutantHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(MutantHandle, DesiredAccess, ObjectAttributes),
	MutantHandle,
	htMutant
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenPartition,
	(PHANDLE PartitionHandle, ULONG DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(PartitionHandle, DesiredAccess, ObjectAttributes),
	PartitionHandle,
	htPartition
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenPrivateNamespace,
	(PHANDLE NamespaceHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PVOID BoundaryDescriptor),
	(NamespaceHandle, DesiredAccess, ObjectAttributes, BoundaryDescriptor),
	NamespaceHandle,
	htDirectory // exhamining ntoskrnl!NtCreatePrivateNamespace shows this is a Directory object. There is no Namesace kernel object type.
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenProcess,
	(PHANDLE ProcessHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PVOID ClientId),
	(ProcessHandle, DesiredAccess, ObjectAttributes, ClientId),
	ProcessHandle,
	htProcess
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenProcessToken,
	(HANDLE ProcessHandle, ACCESS_MASK DesiredAccess, PHANDLE TokenHandle),
	(ProcessHandle, DesiredAccess, TokenHandle),
	TokenHandle,
	htToken
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenProcessTokenEx,
	(HANDLE ProcessHandle, ACCESS_MASK DesiredAccess, ULONG HandleAttributes, PHANDLE TokenHandle),
	(ProcessHandle, DesiredAccess, HandleAttributes, TokenHandle),
	TokenHandle,
	htToken
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenRegistryTransaction,
	(PHANDLE RegistryTransactionHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(RegistryTransactionHandle, DesiredAccess, ObjectAttributes),
	RegistryTransactionHandle,
	htRegistryTransaction
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenResourceManager,
	(PHANDLE ResourceManagerHandle, ACCESS_MASK DesiredAccess, HANDLE TransactionManagerHandle, LPGUID ResourceManagerGuid, POBJECT_ATTRIBUTES ObjectAttributes),
	(ResourceManagerHandle, DesiredAccess, TransactionManagerHandle, ResourceManagerGuid, ObjectAttributes),
	ResourceManagerHandle,
	htTmRm
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenSection,
	(PHANDLE SectionHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(SectionHandle, DesiredAccess, ObjectAttributes),
	SectionHandle,
	htSection
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenSemaphore,
	(PHANDLE SemaphoreHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(SemaphoreHandle, DesiredAccess, ObjectAttributes),
	SemaphoreHandle,
	htSemaphore
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenSession,
	(PHANDLE SessionHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(SessionHandle, DesiredAccess, ObjectAttributes),
	SessionHandle,
	htSession
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenSymbolicLinkObject,
	(PHANDLE SymbolicLinkHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(SymbolicLinkHandle, DesiredAccess, ObjectAttributes),
	SymbolicLinkHandle,
	htSymbolicLink
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenThread,
	(PHANDLE ThreadHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PVOID ClientId),
	(ThreadHandle, DesiredAccess, ObjectAttributes, ClientId),
	ThreadHandle,
	htThread
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenThreadToken,
	(HANDLE ThreadHandle, ACCESS_MASK DesiredAccess, BOOLEAN OpenAsSelf, PHANDLE TokenHandle),
	(ThreadHandle, DesiredAccess, OpenAsSelf, TokenHandle),
	TokenHandle,
	htToken
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenThreadTokenEx,
	(HANDLE ThreadHandle, ACCESS_MASK DesiredAccess, BOOLEAN OpenAsSelf, ULONG HandleAttributes, PHANDLE TokenHandle),
	(ThreadHandle, DesiredAccess, OpenAsSelf, HandleAttributes, TokenHandle),
	TokenHandle,
	htToken
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenTimer,
	(PHANDLE TimerHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(TimerHandle, DesiredAccess, ObjectAttributes),
	TimerHandle,
	htTimer
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenTransaction,
	(PHANDLE TransactionHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, LPGUID Uow, HANDLE TmHandle),
	(TransactionHandle, DesiredAccess, ObjectAttributes, Uow, TmHandle),
	TransactionHandle,
	htTmTx
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtOpenTransactionManager,
	(PHANDLE TransactionManagerHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PUNICODE_STRING LogFileName, LPGUID TmIdentity, ULONG OpenOptions),
	(TransactionManagerHandle, DesiredAccess, ObjectAttributes, LogFileName, TmIdentity, OpenOptions),
	TransactionManagerHandle,
	htTmTm
)

//
// ntdll!NtCreate*
//


DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateCrossVmEvent,
	(PHANDLE EventHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG Unknown1, PVOID Unknown2, GUID* Guid),
	(EventHandle, DesiredAccess, ObjectAttributes, Unknown1, Unknown2, Guid),
	EventHandle,
	htEvent
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateCrossVmMutant,
	(PHANDLE MutantHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG Unknown1, PVOID Unknown2, GUID* Guid),
	(MutantHandle, DesiredAccess, ObjectAttributes, Unknown1, Unknown2, Guid),
	MutantHandle,
	htMutant
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateDebugObject,
	(PHANDLE DebugObjectHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, BOOLEAN KillProcessOnExit),
	(DebugObjectHandle, DesiredAccess, ObjectAttributes, KillProcessOnExit),
	DebugObjectHandle,
	htDebugObject
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateDirectoryObject,
	(PHANDLE DirectoryHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(DirectoryHandle, DesiredAccess, ObjectAttributes),
	DirectoryHandle,
	htDirectory
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateDirectoryObjectEx,
	(PHANDLE DirectoryHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, HANDLE ShadowDirectoryHandle, ULONG Flags),
	(DirectoryHandle, DesiredAccess, ObjectAttributes, ShadowDirectoryHandle, Flags),
	DirectoryHandle,
	htDirectory
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateEnlistment,
	(PHANDLE EnlistmentHandle, ACCESS_MASK DesiredAccess, HANDLE ResourceManagerHandle, HANDLE TransactionHandle, POBJECT_ATTRIBUTES ObjectAttributes, ULONG CreateOptions, NOTIFICATION_MASK NotificationMask, PVOID EnlistmentKey),
	(EnlistmentHandle, DesiredAccess, ResourceManagerHandle, TransactionHandle, ObjectAttributes, CreateOptions, NotificationMask, EnlistmentKey),
	EnlistmentHandle,
	htTmEn
)

typedef enum _EVENT_TYPE {
	NotificationEvent,
	SynchronizationEvent
} EVENT_TYPE, * PEVENT_TYPE;

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateEvent,
	(PHANDLE EventHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, EVENT_TYPE EventType, BOOLEAN InitialState),
	(EventHandle, DesiredAccess, ObjectAttributes, EventType, InitialState),
	EventHandle,
	htEvent
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateEventPair,
	(PHANDLE EventPairHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(EventPairHandle, DesiredAccess, ObjectAttributes),
	EventPairHandle,
	htEvent
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateFile,
	(PHANDLE FileHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PIO_STATUS_BLOCK IoStatusBlock, PLARGE_INTEGER AllocationSize, ULONG FileAttributes, ULONG ShareAccess, ULONG CreateDisposition, ULONG CreateOptions, PVOID EaBuffer, ULONG EaLength),
	(FileHandle, DesiredAccess, ObjectAttributes, IoStatusBlock, AllocationSize, FileAttributes, ShareAccess, CreateDisposition, CreateOptions, EaBuffer, EaLength),
	FileHandle,
	htFile
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateIoCompletion,
	(PHANDLE IoCompletionHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG NumberOfConcurrentThreads),
	(IoCompletionHandle, DesiredAccess, ObjectAttributes, NumberOfConcurrentThreads),
	IoCompletionHandle,
	htIoCompletion
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateIRTimer,
	(PHANDLE TimerHandle, ACCESS_MASK DesiredAccess),
	(TimerHandle, DesiredAccess),
	TimerHandle,
	htTimer
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateJobObject,
	(PHANDLE JobHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(JobHandle, DesiredAccess, ObjectAttributes),
	JobHandle,
	htJob
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateKey,
	(PHANDLE KeyHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG TitleIndex, PUNICODE_STRING Class, ULONG CreateOptions, PULONG Disposition),
	(KeyHandle, DesiredAccess, ObjectAttributes, TitleIndex, Class, CreateOptions, Disposition),
	KeyHandle,
	htKey
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateKeyedEvent,
	(PHANDLE KeyedEventHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG Reserved),
	(KeyedEventHandle, DesiredAccess, ObjectAttributes, Reserved),
	KeyedEventHandle,
	htKeyedEvent
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateKeyTransacted,
	(PHANDLE KeyHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG TitleIndex, PUNICODE_STRING Class, ULONG CreateOptions, HANDLE TransactionHandle, PULONG Disposition),
	(KeyHandle, DesiredAccess, ObjectAttributes, TitleIndex, Class, CreateOptions, TransactionHandle, Disposition),
	KeyHandle,
	htKey
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateLowBoxToken,
	(PHANDLE TokenHandle, HANDLE OriginalHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PSID Sid, DWORD CapabilityCount, PSID_AND_ATTRIBUTES Capabilities, DWORD HandleCount, PHANDLE Handles),
	(TokenHandle, OriginalHandle, DesiredAccess, ObjectAttributes, Sid, CapabilityCount, Capabilities, HandleCount, Handles),
	TokenHandle,
	htToken
)

DF_DETOUR_HANDLE1(
	NTSTATUS, NTAPI,
	NtCreateMailslotFile,
	(PHANDLE FileHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PIO_STATUS_BLOCK IoStatusBlock, ULONG CreateOptions, ULONG MailslotQuota, ULONG MaxMessageSize, PLARGE_INTEGER ReadTimeOut),
	(FileHandle, DesiredAccess, ObjectAttributes, IoStatusBlock, CreateOptions, MailslotQuota, MaxMessageSize, ReadTimeOut),
	FileHandle,
	htFile
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateMutant,
	(PHANDLE MutantHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, BOOLEAN InitialOwner),
	(MutantHandle, DesiredAccess, ObjectAttributes, InitialOwner),
	MutantHandle,
	htMutant
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateNamedPipeFile,
	(PHANDLE FileHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PIO_STATUS_BLOCK IoStatusBlock, ULONG ShareAccess, ULONG CreateDisposition, ULONG CreateOptions, BOOLEAN WriteModeMessage, BOOLEAN ReadModeMessage, BOOLEAN NonBlocking, ULONG MaxInstances, ULONG InBufferSize, ULONG OutBufferSize, PLARGE_INTEGER DefaultTimeOut),
	(FileHandle, DesiredAccess, ObjectAttributes, IoStatusBlock, ShareAccess, CreateDisposition, CreateOptions, WriteModeMessage, ReadModeMessage, NonBlocking, MaxInstances, InBufferSize, OutBufferSize, DefaultTimeOut),
	FileHandle,
	htFile
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreatePartition,
	(PHANDLE PartitionHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG PreferredNode),
	(PartitionHandle, DesiredAccess, ObjectAttributes, PreferredNode),
	PartitionHandle,
	htPartition
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreatePort,
	(PHANDLE PortHandle, POBJECT_ATTRIBUTES ObjectAttributes, ULONG MaxConnectInfoLength, ULONG MaxDataLength, PULONG Reserved),
	(PortHandle, ObjectAttributes, MaxConnectInfoLength, MaxDataLength, Reserved),
	PortHandle,
	htALPCPort
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreatePrivateNamespace,
	(PHANDLE NamespaceHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PVOID BoundaryDescriptor),
	(NamespaceHandle, DesiredAccess, ObjectAttributes, BoundaryDescriptor),
	NamespaceHandle,
	htDirectory // exhamining ntoskrnl!NtCreatePrivateNamespace shows this is a Directory object. There is no Namesace kernel object type.
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateProcess,
	(PHANDLE ProcessHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, HANDLE ParentProcess, BOOLEAN InheritObjectTable, HANDLE SectionHandle, HANDLE DebugPort, HANDLE ExceptionPort),
	(ProcessHandle, DesiredAccess, ObjectAttributes, ParentProcess, InheritObjectTable, SectionHandle, DebugPort, ExceptionPort),
	ProcessHandle,
	htProcess
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateProcessEx,
	(PHANDLE ProcessHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, HANDLE ParentProcess, ULONG Flags, HANDLE SectionHandle, HANDLE DebugPort, HANDLE ExceptionPort, BOOLEAN InJob),
	(ProcessHandle, DesiredAccess, ObjectAttributes, ParentProcess, Flags, SectionHandle, DebugPort, ExceptionPort, InJob),
	ProcessHandle,
	htProcess
)

typedef enum _KPROFILE_SOURCE {
	ProfileTime,
	ProfileAlignmentFixup,
	ProfileTotalIssues,
	ProfilePipelineDry,
	ProfileLoadInstructions,
	ProfilePipelineFrozen,
	ProfileBranchInstructions,
	ProfileTotalNonissues,
	ProfileDcacheMisses,
	ProfileIcacheMisses,
	ProfileCacheMisses,
	ProfileBranchMispredictions,
	ProfileStoreInstructions,
	ProfileFpInstructions,
	ProfileIntegerInstructions,
	Profile2Issue,
	Profile3Issue,
	Profile4Issue,
	ProfileSpecialInstructions,
	ProfileTotalCycles,
	ProfileIcacheIssues,
	ProfileDcacheAccesses,
	ProfileMemoryBarrierCycles,
	ProfileLoadLinkedIssues,
	ProfileMaximum
} KPROFILE_SOURCE, * PKPROFILE_SOURCE;

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateProfile,
	(PHANDLE ProfileHandle, HANDLE Process, PVOID ImageBase, ULONG ImageSize, ULONG BucketSize, PVOID Buffer, ULONG BufferSize, KPROFILE_SOURCE ProfileSource, KAFFINITY Affinity),
	(ProfileHandle, Process, ImageBase, ImageSize, BucketSize, Buffer, BufferSize, ProfileSource, Affinity),
	ProfileHandle,
	htProfile
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateProfileEx,
	(PHANDLE ProfileHandle, HANDLE Process, PVOID ProfileBase, SIZE_T ProfileSize, ULONG BucketSize, PULONG Buffer, ULONG BufferSize, KPROFILE_SOURCE ProfileSource, ULONG GroupAffinityCount, PGROUP_AFFINITY GroupAffinity),
	(ProfileHandle, Process, ProfileBase, ProfileSize, BucketSize, Buffer, BufferSize, ProfileSource, GroupAffinityCount, GroupAffinity),
	ProfileHandle,
	htProfile
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateRegistryTransaction,
	(PHANDLE RegistryTransactionHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, DWORD Flags),
	(RegistryTransactionHandle, DesiredAccess, ObjectAttributes, Flags),
	RegistryTransactionHandle,
	htRegistryTransaction
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateResourceManager,
	(PHANDLE ResourceManagerHandle, ACCESS_MASK DesiredAccess, HANDLE TransactionManagerHandle, LPGUID RmGuid, POBJECT_ATTRIBUTES ObjectAttributes, ULONG CreateOptions, PUNICODE_STRING Description),
	(ResourceManagerHandle, DesiredAccess, TransactionManagerHandle, RmGuid, ObjectAttributes, CreateOptions, Description),
	ResourceManagerHandle,
	htTmRm
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateSection,
	(PHANDLE SectionHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PLARGE_INTEGER MaximumSize, ULONG SectionPageProtection, ULONG AllocationAttributes, HANDLE FileHandle),
	(SectionHandle, DesiredAccess, ObjectAttributes, MaximumSize, SectionPageProtection, AllocationAttributes, FileHandle),
	SectionHandle,
	htSection
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateSectionEx,
	(PHANDLE SectionHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PLARGE_INTEGER MaximumSize, ULONG SectionPageProtection, ULONG AllocationAttributes, HANDLE FileHandle, PMEM_EXTENDED_PARAMETER ExtendedParameters, ULONG ExtendedParameterCount),
	(SectionHandle, DesiredAccess, ObjectAttributes, MaximumSize, SectionPageProtection, AllocationAttributes, FileHandle, ExtendedParameters, ExtendedParameterCount),
	SectionHandle,
	htSection
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateSemaphore,
	(PHANDLE SemaphoreHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG InitialCount, ULONG MaximumCount),
	(SemaphoreHandle, DesiredAccess, ObjectAttributes, InitialCount, MaximumCount),
	SemaphoreHandle,
	htSemaphore
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateSymbolicLinkObject,
	(PHANDLE SymbolicLinkHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PUNICODE_STRING DestinationName),
	(SymbolicLinkHandle, DesiredAccess, ObjectAttributes, DestinationName),
	SymbolicLinkHandle,
	htSymbolicLink
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateThread,
	(PHANDLE ThreadHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, HANDLE ProcessHandle, CLIENT_ID* ClientId, PCONTEXT ThreadContext, LPVOID InitialTeb, BOOLEAN CreateSuspended),
	(ThreadHandle, DesiredAccess, ObjectAttributes, ProcessHandle, ClientId, ThreadContext, InitialTeb, CreateSuspended),
	ThreadHandle,
	htThread
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateThreadEx,
	(PHANDLE ThreadHandle, ACCESS_MASK DesiredAccess, PVOID ObjectAttributes, HANDLE ProcessHandle, PVOID lpStartAddress, PVOID lpParameter, ULONG Flags, SIZE_T StackZeroBits, SIZE_T SizeOfStackCommit, SIZE_T SizeOfStackReserve, PVOID lpBytesBuffer),
	(ThreadHandle, DesiredAccess, ObjectAttributes, ProcessHandle, lpStartAddress, lpParameter, Flags, StackZeroBits, SizeOfStackCommit, SizeOfStackReserve, lpBytesBuffer),
	ThreadHandle,
	htThread
)

typedef EVENT_TYPE TIMER_TYPE;
DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateTimer,
	(PHANDLE TimerHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, TIMER_TYPE TimerType),
	(TimerHandle, DesiredAccess, ObjectAttributes, TimerType),
	TimerHandle,
	htTimer
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateTimer2,
	(PHANDLE TimerHandle, PVOID Reserved1, PVOID Reserved2, ULONG Attributes, ACCESS_MASK DesiredAccess),
	(TimerHandle, Reserved1, Reserved2, Attributes, DesiredAccess),
	TimerHandle,
	htTimer
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateToken,
	(PHANDLE TokenHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, TOKEN_TYPE TokenType, PLUID AuthenticationId, PLARGE_INTEGER ExpirationTime, PTOKEN_USER TokenUser, PTOKEN_GROUPS TokenGroups, PTOKEN_PRIVILEGES TokenPrivileges, PTOKEN_OWNER TokenOwner, PTOKEN_PRIMARY_GROUP TokenPrimaryGroup, PTOKEN_DEFAULT_DACL TokenDefaultDacl, PTOKEN_SOURCE TokenSource),
	(TokenHandle, DesiredAccess, ObjectAttributes, TokenType, AuthenticationId, ExpirationTime, TokenUser, TokenGroups, TokenPrivileges, TokenOwner, TokenPrimaryGroup, TokenDefaultDacl, TokenSource),
	TokenHandle,
	htToken
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateTokenEx,
	(PHANDLE TokenHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, TOKEN_TYPE TokenType, PLUID AuthenticationId, PLARGE_INTEGER ExpirationTime, PTOKEN_USER User, PTOKEN_GROUPS Groups, PTOKEN_PRIVILEGES Privileges, LPVOID UserAttributes, LPVOID DeviceAttributes, PTOKEN_GROUPS DeviceGroups, PTOKEN_MANDATORY_POLICY TokenMandatoryPolicy, PTOKEN_OWNER Owner, PTOKEN_PRIMARY_GROUP PrimaryGroup, PTOKEN_DEFAULT_DACL DefaultDacl, PTOKEN_SOURCE TokenSource),
	(TokenHandle, DesiredAccess, ObjectAttributes, TokenType, AuthenticationId, ExpirationTime, User, Groups, Privileges, UserAttributes, DeviceAttributes, DeviceGroups, TokenMandatoryPolicy, Owner, PrimaryGroup, DefaultDacl, TokenSource),
	TokenHandle,
	htToken
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateTransaction,
	(PHANDLE TransactionHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, LPGUID Uow, HANDLE TmHandle, ULONG CreateOptions, ULONG IsolationLevel, ULONG IsolationFlags, PLARGE_INTEGER Timeout, PUNICODE_STRING Description),
	(TransactionHandle, DesiredAccess, ObjectAttributes, Uow, TmHandle, CreateOptions, IsolationLevel, IsolationFlags, Timeout, Description),
	TransactionHandle,
	htTmTx
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateTransactionManager,
	(PHANDLE TransactionManagerHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, PUNICODE_STRING LogFileName, ULONG CreateOptions, ULONG CommitStrength),
	(TransactionManagerHandle, DesiredAccess, ObjectAttributes, LogFileName, CreateOptions, CommitStrength),
	TransactionManagerHandle,
	htTmTm
)

DF_DETOUR_HANDLE2(
	NTSTATUS,
	NTAPI,
	NtCreateUserProcess,
	(PHANDLE ProcessHandle, PHANDLE ThreadHandle, ACCESS_MASK ProcessDesiredAccess, ACCESS_MASK ThreadDesiredAccess, POBJECT_ATTRIBUTES ProcessObjectAttributes, POBJECT_ATTRIBUTES ThreadObjectAttributes, ULONG ProcessFlags, ULONG ThreadFlags, PVOID ProcessParameters, PVOID CreateInfo, PVOID AttributeList),
	(ProcessHandle, ThreadHandle, ProcessDesiredAccess, ThreadDesiredAccess, ProcessObjectAttributes, ThreadObjectAttributes, ProcessFlags, ThreadFlags, ProcessParameters, CreateInfo, AttributeList),
	ProcessHandle,
	htProcess,
	ThreadHandle,
	htThread
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateWaitablePort,
	(PHANDLE PortHandle, POBJECT_ATTRIBUTES ObjectAttributes, ULONG MaxConnectionInfoLength, ULONG MaxMessageLength, ULONG MaxPoolUsage),
	(PortHandle, ObjectAttributes, MaxConnectionInfoLength, MaxMessageLength, MaxPoolUsage),
	PortHandle,
	htALPCPort
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateWaitCompletionPacket,
	(PHANDLE WaitCompletionPacketHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes),
	(WaitCompletionPacketHandle, DesiredAccess, ObjectAttributes),
	WaitCompletionPacketHandle,
	htWaitCompletionPacket
)

DF_DETOUR_HANDLE1(
	NTSTATUS,
	NTAPI,
	NtCreateWorkerFactory,
	(PHANDLE WorkerFactoryHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, HANDLE CompletionPortHandle, HANDLE WorkerProcessHandle, PVOID StartRoutine, PVOID StartParameter, ULONG MaxThreadCount, SIZE_T StackReserve, SIZE_T StackCommit),
	(WorkerFactoryHandle, DesiredAccess, ObjectAttributes, CompletionPortHandle, WorkerProcessHandle, StartRoutine, StartParameter, MaxThreadCount, StackReserve, StackCommit),
	WorkerFactoryHandle,
	htTpWorkerFactory
)

END_NO_FPO

WonderLeakLeakType winhandle_leaktypes[HandleType::htMAX] = { WonderLeakLeakType::ltNone };

bool winhandle_ipc_write(IPCClient* _ipc, uint32_t _tid)
{
	for (size_t i = HandleType::htBEGIN; i < HandleType::htMAX; i++)
	{
		if (!winhandle_traces[i].ipcWrite(
			_ipc, _tid,
			[_handle_type = winhandle_traces[i].getHandleType(), _handle_name = winhandle_traces[i].getHandleName(), _ipc](HANDLE _key, const TRACE_METADATA& _meta, WonderLeakMemoryLeak& _leak)->bool
		{
			if (winhandle_leaktypes[_handle_type] == WonderLeakLeakType::ltNone)
			{
				std::wstring nameW;

				// The largest we will have is "Windows Handle WaitCompletionPacket" is 35 charachters, so we round this up and reserve 48 charachters.
				nameW.reserve(48);

				nameW.append(L"Windows Handle ");

				nameW.append(_handle_name);

				auto leak_type = user_leak_type_create(_ipc, nameW.c_str(), nameW.size());

				if (leak_type == WonderLeakLeakType::ltNone) {
					return false;
				}

				winhandle_leaktypes[_handle_type] = leak_type;
			}

			_leak.type = winhandle_leaktypes[_handle_type];
			_leak.flags = _meta.flags;
			_leak.heap = INVALID_HEAP_PTR;
			_leak.value = (decltype(WonderLeakMemoryLeak::value))_key;
			_leak.sz = HANDLE_ALLOCATION_SZ;
			_leak.tid = _meta.tid;
			_leak.aid = _meta.aid;
			_leak.hash = _meta.hash;

			// we have no allocation trace data to record, so we set this to 0.
			_leak.data_sz = 0;

			return true;
		}
		)) {
			return false;
		}
	}

	return true;
}

//
// 
//

static DetourFunctions winhandle_detour_functions[] = {
	// ntdll!NtClose
	DF_DLLEXPORT(L"ntdll.dll", NtClose, DF_FLAGS_NONE),
	// ntdll!NtDuplicateObject
	DF_DLLEXPORT(L"ntdll.dll", NtDuplicateObject, DF_FLAGS_NONE),
	// ntdll!NtLoadKey*
	DF_DLLEXPORT(L"ntdll.dll", NtLoadKey3, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtLoadKeyEx, DF_FLAGS_OPTIONAL),
	// ntdll!NtOpen*
	DF_DLLEXPORT(L"ntdll.dll", NtOpenDirectoryObject, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenEnlistment, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenEvent, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenEventPair, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenFile, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenIoCompletion, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenJobObject, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenKey, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenKeyEx, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenKeyTransacted, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenKeyTransactedEx, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenKeyedEvent, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenMutant, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenPartition, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenPrivateNamespace, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenProcess, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenProcessToken, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenProcessTokenEx, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenRegistryTransaction, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenResourceManager, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenSection, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenSemaphore, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenSession, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenSymbolicLinkObject, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenThread, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenThreadToken, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenThreadTokenEx, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenTimer, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenTransaction, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtOpenTransactionManager, DF_FLAGS_OPTIONAL),
	// ntdll!NtCreate*
	DF_DLLEXPORT(L"ntdll.dll", NtCreateCrossVmEvent, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateCrossVmMutant, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateDebugObject, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateDirectoryObject, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateDirectoryObjectEx, DF_FLAGS_OPTIONAL),
	//DF_DLLEXPORT(L"ntdll.dll", NtCreateEnclave, DF_FLAGS_OPTIONAL), // <-- NtTerminateEnclave via VOID * BaseAddress(not a HANDLE)
	DF_DLLEXPORT(L"ntdll.dll", NtCreateEnlistment, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateEvent, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateEventPair, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateFile, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateIoCompletion, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateIRTimer, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateJobObject, DF_FLAGS_OPTIONAL),
	//DF_DLLEXPORT(L"ntdll.dll", NtCreateJobSet, DF_FLAGS_OPTIONAL), // <-- does not create a HANDLE
	DF_DLLEXPORT(L"ntdll.dll", NtCreateKey, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateKeyedEvent, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateKeyTransacted, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateLowBoxToken, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateMailslotFile, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateMutant, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateNamedPipeFile, DF_FLAGS_OPTIONAL),
	//DF_DLLEXPORT(L"ntdll.dll", NtCreatePagingFile, DF_FLAGS_OPTIONAL), // <-- does not create a HANDLE
	DF_DLLEXPORT(L"ntdll.dll", NtCreatePartition, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreatePort, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreatePrivateNamespace, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateProcess, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateProcessEx, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateProfile, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateProfileEx, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateRegistryTransaction, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateResourceManager, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateSection, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateSectionEx, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateSemaphore, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateSymbolicLinkObject, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateThread, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateThreadEx, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateTimer, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateTimer2, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateToken, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateTokenEx, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateTransaction, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateTransactionManager, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateUserProcess, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateWaitablePort, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"ntdll.dll", NtCreateWaitCompletionPacket, DF_FLAGS_OPTIONAL),
	//DF_DLLEXPORT(L"ntdll.dll", NtCreateWnfStateName, DF_FLAGS_OPTIONAL), // <-- does not create a HANDLE. delete PWNF_STATE_NAME StateName via NtDeleteWnfStateName
	DF_DLLEXPORT(L"ntdll.dll", NtCreateWorkerFactory, DF_FLAGS_OPTIONAL),
	DF_END
};

DetourGroup winhandle_detour_group = {
	WonderLeakLeakType::lpWindowsHandle,
	winhandle_init,
	nullptr,
	winhandle_ipc_write,
	winhandle_detour_functions,
	DetourGroupStatus::gsInactive
};

/*
0x000000000009E7E0  -    Export  -        23  -  NtDeleteAtom
0x000000000009E800  -    Export  -        23  -  NtDeleteBootEntry
0x000000000009E820  -    Export  -        23  -  NtDeleteDriverEntry
0x000000000009E840  -    Export  -        23  -  NtDeleteFile
0x000000000009E860  -    Export  -        23  -  NtDeleteKey
0x000000000009E880  -    Export  -        23  -  NtDeleteObjectAuditAlarm
0x000000000009E8A0  -    Export  -        23  -  NtDeletePrivateNamespace
0x000000000009E8C0  -    Export  -        23  -  NtDeleteValueKey
0x000000000009E8E0  -    Export  -        23  -  NtDeleteWnfStateData
0x000000000009E900  -    Export  -        23  -  NtDeleteWnfStateName

0x00000000000A05C0  -    Export  -        23  -  NtTerminateEnclave
0x00000000000A05E0  -    Export  -        23  -  NtTerminateJobObject
0x000000000009D390  -    Export  -        23  -  NtTerminateProcess
0x000000000009D870  -    Export  -        23  -  NtTerminateThread
*/
