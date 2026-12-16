#include "../Common/pch.h"
#include "notification.h"
#include "winternal.h"

std::vector<NOTIFICATION_DLL_LOAD_CALLBACK> dll_load_callbacks;

// notification_dllcallback is called *before* the module has its init routine called which it what
// we want in case the module allocates and we then want to trace its call stack. Hooking
// ntdll!LdrLoadDll will onl give us the module load *after* the init routine has been called
// which leaves the modules ranges unset during its initialization.
VOID CALLBACK notification_dllcallback(ULONG NotificationReason, _In_ LDR_DLL_NOTIFICATION_DATA* NotificationData, _In_opt_ PVOID Context)
{
	if (NotificationReason == LDR_DLL_NOTIFICATION_REASON_LOADED)
	{
		for (auto& callback : dll_load_callbacks)
		{
			if (NotificationData->Loaded.BaseDllName == nullptr) {
				continue;
			}

			if (NotificationData->Loaded.BaseDllName->Buffer == nullptr) {
				continue;
			}

			callback(
				NotificationData->Loaded.BaseDllName->Buffer,
				NotificationData->Loaded.DllBase,
				NotificationData->Loaded.SizeOfImage
			);
		}
	}
}

void* notification_dllcookie = nullptr;

bool notification_init(void)
{
	bool success = false;

	do
	{
		auto ntdll = GetModuleHandleW(L"ntdll.dll");
		if (ntdll == NULL) {
			BREAK_ASSERT;
		}

		// Note: Requires Windows Vista/Server 2008 and above.
		auto pLdrRegisterDllNotification = (LdrRegisterDllNotification)GetProcAddress(ntdll, "LdrRegisterDllNotification");
		if (pLdrRegisterDllNotification == nullptr) {
			BREAK_ASSERT;
		}

		if (!NT_SUCCESS(pLdrRegisterDllNotification(0, notification_dllcallback, nullptr, &notification_dllcookie))) {
			BREAK_ASSERT;
		}

		success = true;

	} while (0);

	return success;
}

bool notification_cleanup(void)
{
	bool success = false;

	do
	{
		auto ntdll = GetModuleHandleW(L"ntdll.dll");
		if (ntdll == NULL) {
			BREAK_ASSERT;
		}

		// Note: Requires Windows Vista/Server 2008 and above.
		auto pLdrUnregisterDllNotification = (LdrUnregisterDllNotification)GetProcAddress(ntdll, "LdrUnregisterDllNotification");
		if (pLdrUnregisterDllNotification == nullptr) {
			BREAK_ASSERT;
		}

		pLdrUnregisterDllNotification(notification_dllcookie);

		success = true;

	} while (0);

	return success;
}

bool notification_add_dll_load_callback(NOTIFICATION_DLL_LOAD_CALLBACK _callback)
{
	if (_callback == nullptr) {
		return false;
	}

	dll_load_callbacks.emplace_back(_callback);

	return true;
}

bool notification_remove_dll_load_callback(NOTIFICATION_DLL_LOAD_CALLBACK _callback)
{
	if (_callback == nullptr) {
		return false;
	}

	dll_load_callbacks.erase(
		std::remove_if(
			dll_load_callbacks.begin(),
			dll_load_callbacks.end(),
			[&_callback](NOTIFICATION_DLL_LOAD_CALLBACK _element)->bool
			{
				return (_element == _callback);
			}
		),
		dll_load_callbacks.end()
	);

	return true;
}