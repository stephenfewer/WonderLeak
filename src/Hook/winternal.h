#pragma once

typedef struct _LDR_DLL_LOADED_NOTIFICATION_DATA {
	ULONG Flags;                    //Reserved.
	PCUNICODE_STRING FullDllName;   //The full path name of the DLL module.
	PCUNICODE_STRING BaseDllName;   //The base file name of the DLL module.
	PVOID DllBase;                  //A pointer to the base address for the DLL in memory.
	ULONG SizeOfImage;              //The size of the DLL image, in bytes.
} LDR_DLL_LOADED_NOTIFICATION_DATA, * PLDR_DLL_LOADED_NOTIFICATION_DATA;

typedef struct _LDR_DLL_UNLOADED_NOTIFICATION_DATA {
	ULONG Flags;                    //Reserved.
	PCUNICODE_STRING FullDllName;   //The full path name of the DLL module.
	PCUNICODE_STRING BaseDllName;   //The base file name of the DLL module.
	PVOID DllBase;                  //A pointer to the base address for the DLL in memory.
	ULONG SizeOfImage;              //The size of the DLL image, in bytes.
} LDR_DLL_UNLOADED_NOTIFICATION_DATA, * PLDR_DLL_UNLOADED_NOTIFICATION_DATA;

typedef union _LDR_DLL_NOTIFICATION_DATA {
	LDR_DLL_LOADED_NOTIFICATION_DATA Loaded;
	LDR_DLL_UNLOADED_NOTIFICATION_DATA Unloaded;
} LDR_DLL_NOTIFICATION_DATA, * PLDR_DLL_NOTIFICATION_DATA;

typedef VOID(CALLBACK* LDR_DLL_NOTIFICATION_CALLBACK)(_In_ ULONG NotificationReason, _In_ LDR_DLL_NOTIFICATION_DATA* NotificationData, _In_opt_ PVOID Context);

typedef NTSTATUS(NTAPI* LdrRegisterDllNotification)(
	_In_ ULONG Flags,
	_In_ LDR_DLL_NOTIFICATION_CALLBACK NotificationFunction,
	_In_opt_ PVOID Context,
	_Out_ PVOID* Cookie
	);

typedef NTSTATUS(NTAPI* LdrUnregisterDllNotification)(
	_In_ PVOID Cookie
	);

#define LDR_DLL_NOTIFICATION_REASON_LOADED			1
#define LDR_DLL_NOTIFICATION_REASON_UNLOADED		2

typedef DWORD(WINAPI* GetModuleBaseNameW)(
	_In_ HANDLE hProcess,
	_In_ HMODULE hModule,
	_Out_ wchar_t* lpBaseName,
	_In_ DWORD nSize
	);

typedef NTSTATUS(NTAPI* NTQUERYOBJECT)(
	_In_opt_ HANDLE Handle,
	_In_ OBJECT_INFORMATION_CLASS ObjectInformationClass,
	_Out_writes_bytes_opt_(ObjectInformationLength) PVOID ObjectInformation,
	_In_ ULONG ObjectInformationLength,
	_Out_opt_ PULONG ReturnLength
	);

#define STATUS_SUCCESS					0
#define STATUS_INFO_LENGTH_MISMATCH		0xC0000004
//#define STATUS_BUFFER_TOO_SMALL       0xC0000023

#define ThreadBasicInformation			0

typedef struct _THREAD_BASIC_INFORMATION {
	NTSTATUS                ExitStatus;
	PVOID                   TebBaseAddress;
	CLIENT_ID               ClientId;
	KAFFINITY               AffinityMask;
	KPRIORITY               Priority;
	KPRIORITY               BasePriority;
} THREAD_BASIC_INFORMATION, * PTHREAD_BASIC_INFORMATION;

typedef NTSTATUS (NTAPI* NTQUERYINFORMATIONTHREAD)(
	_In_ HANDLE ThreadHandle,
	_In_ THREADINFOCLASS ThreadInformationClass,
	_Out_ PVOID ThreadInformation,
	_In_ ULONG ThreadInformationLength,
	_Out_opt_ PULONG ReturnLength
);