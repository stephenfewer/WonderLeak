#include "../Common/pch.h"
// libs
#include "detours.h"
// application
#include "detour.h"
#include "hook.h"
#include "notification.h"
#include "is.h"
#include "winternal.h"

HMODULE detour_enumeratemodules(_In_opt_ HMODULE hModuleLast)
{
	PBYTE pbLast = (PBYTE)hModuleLast + 0x10000;// MM_ALLOCATION_GRANULARITY;

	MEMORY_BASIC_INFORMATION mbi = { 0 };

	for (;; pbLast = (PBYTE)mbi.BaseAddress + mbi.RegionSize)
	{
		if (VirtualQuery(pbLast, &mbi, sizeof(mbi)) <= 0) {
			break;
		}

		if (mbi.Type != MEM_IMAGE) {
			continue;
		}

		if ((mbi.State != MEM_COMMIT) || ((mbi.Protect & 0xff) == PAGE_NOACCESS) || (mbi.Protect & PAGE_GUARD)) {
			continue;
		}

		return (HMODULE)pbLast;
	}
	return NULL;
}

HMODULE detour_findmodule(const wchar_t* _find_name)
{
	DEBUGBREAK_ASSERT(_find_name != nullptr);

	if (_find_name == nullptr) {
		return NULL;
	}

	auto find_length = wcslen(_find_name);

	DEBUGBREAK_ASSERT(find_length != 0);

	if (find_length == 0) {
		return NULL;
	}

	for (HMODULE module_base = NULL; (module_base = detour_enumeratemodules(module_base)) != NULL;)
	{
		static GetModuleBaseNameW pGetModuleBaseNameW = nullptr;
		if (pGetModuleBaseNameW == nullptr)
		{
			auto kernel32 = GetModuleHandleW(L"kernel32.dll");
			if (kernel32 == NULL) {
				BREAK_ASSERT;
			}

			// Note: this is in kernel32 on Win7/2008 and above, below (XP/2003/Vista) it is in psapi.dll
			pGetModuleBaseNameW = (GetModuleBaseNameW)GetProcAddress(kernel32, "K32GetModuleBaseNameW");
			if (pGetModuleBaseNameW == nullptr)
			{
				// Note: We are not supposed to LoadLibrary in DllMain as it may cause deadlock.
				// https://docs.microsoft.com/en-us/windows/win32/dlls/dynamic-link-library-best-practices
				// It should work however so we proceed to laod psapi.dll.

				auto psapi = LoadLibraryExW(
					L"psapi.dll",
					nullptr,
					LOAD_LIBRARY_SEARCH_SYSTEM32
				);
				if (psapi == NULL) {
					BREAK_ASSERT;
				}

				pGetModuleBaseNameW = (GetModuleBaseNameW)GetProcAddress(psapi, "GetModuleBaseNameW");
				if (pGetModuleBaseNameW == nullptr) {
					BREAK_ASSERT;
				}
			}
		}

		wchar_t name[MAX_PATH] = { 0 };

		if (pGetModuleBaseNameW(GetCurrentProcess(), module_base, name, ARRAYSIZE(name)) == 0) {
			continue;
		}

		auto length = wcslen(name);

		if (length != find_length) {
			continue;
		}

		auto result = module_base;

		for (size_t i = 0; i < length; i++)
		{
			auto c1 = name[i];

			auto c2 = _find_name[i];

			if (c2 == DF_FILTER_DIGIT_CHAR)
			{
				if (!iswdigit(c1))
				{
					result = NULL;
					break;
				}
			}
			else if (c1 != c2)
			{
				if (towlower(c1) != towlower(c2))
				{
					result = NULL;
					break;
				}
			}
		}

		if (result != NULL)
		{
			HMODULE mod = NULL;

			// We call GetModuleHandleExW to change the ref count (as we have discovered the module
			// by manually searching for it).
			// If we were to use GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, then we could just ignore this call.
			if (!GetModuleHandleExW(0, name, &mod)) {
				break;
			}

			DEBUGBREAK_ASSERT(result == mod);

			return mod;
		}

	} // for (HMODULE module_base = NULL; (module_base = detour_enumeratemodules(module_base)) != NULL;)

	return NULL;
}

bool detour_detach(DetourGroup* _group/*, const wchar_t* _dllname_filter*/)
{
	bool success = false;

	do
	{
		if (_group == nullptr) {
			BREAK_ASSERT;
		}

		// we can only detach an active group
		if (_group->status != DetourGroupStatus::gsActive) {
			break;
		}

		if (DetourTransactionBegin() != NO_ERROR) {
			BREAK_ASSERT;
		}

		if (DetourUpdateThread(GetCurrentThread()) == NO_ERROR)
		{
			success = true;

			for (size_t i = 0; _group->function_group[i].pDetour != nullptr; i++)
			{
				if ((_group->function_group[i].resolver.flags & DF_FLAGS_IGNORE) == DF_FLAGS_IGNORE) {
					continue;
				}

				DEBUGBREAK_ASSERT(_group->function_group[i].ppPointerThunk != nullptr);
				DEBUGBREAK_ASSERT(_group->function_group[i].ppPointerOrig != nullptr);
				DEBUGBREAK_ASSERT(*_group->function_group[i].ppPointerThunk != nullptr);
				DEBUGBREAK_ASSERT(*_group->function_group[i].ppPointerOrig != nullptr);
				DEBUGBREAK_ASSERT(_group->function_group[i].pDetour != nullptr);


				if ((_group->function_group[i].resolver.flags & DF_FLAGS_PIN) == DF_FLAGS_PIN) {
					continue;
				}

				if (DetourDetach(_group->function_group[i].ppPointerThunk, _group->function_group[i].pDetour) != NO_ERROR)
				{
					DEBUGBREAK_PRINT("Error: DetourDetach");

					success = false;

					break;
				}

				_group->function_group[i].ppPointerThunk = nullptr;
				_group->function_group[i].pDetour = nullptr;

			} // for (size_t i = 0; _group->function_group[i].pDetour != nullptr; i++)
		}

		if (!success)
		{
			if (DetourTransactionAbort() != NO_ERROR) {
				BREAK_ASSERT;
			}

			break;
		}

		if (DetourTransactionCommit() != NO_ERROR)
		{
			success = false;

			BREAK_ASSERT;
		}

		_group->status = DetourGroupStatus::gsInactive;

		if (_group->cleanup != nullptr)
		{
			if (!_group->cleanup())
			{
				DEBUGBREAK_PRINT("Error: detour group cleanup()");

				success = false;
			}
			else {
				_group->cleanup = nullptr;
			}
		}

	} while (0);

	return success;
}

bool detour_attach(DetourGroup* _group, const wchar_t* _dllname_filter)
{
	bool success = false;

	do
	{
		if (_group == nullptr) {
			BREAK_ASSERT;
		}

		// ignore disabled groups for both attach.
		if (_group->status == DetourGroupStatus::gsDisabled) {
			break;
		}

		// we cannot attach to an active group.
		if (_group->status == DetourGroupStatus::gsActive) {
			break;
		}

		DEBUGBREAK_ASSERT((_group->status == DetourGroupStatus::gsInactive) || (_group->status == DetourGroupStatus::gsDisabledButResolve));

		auto perform_transaction = false;

		for (size_t i = 0; _group->function_group[i].pDetour != nullptr; i++)
		{
			bool resolved_module = false;

			bool resolved_function = false;

			do
			{
				if ((_group->function_group[i].resolver.flags & DF_FLAGS_FILTER_BELOW_WIN10) == DF_FLAGS_FILTER_BELOW_WIN10)
				{
					if (is_windows10orgreater()) {
						break;
					}
				}

				switch (_group->function_group[i].resolver.type)
				{
				case DetourFunctionResolverType::DllExport:
				{
					if (_dllname_filter != nullptr)
					{
						// Note: We are performing case insensative string compare here.
						if (_wcsicmp(_group->function_group[i].resolver.dllexport.dll_name, _dllname_filter) != 0) {
							break;
						}
					}

					HMODULE mod = NULL;

					if ((_group->function_group[i].resolver.flags & DF_FLAGS_FILTER_MODULE) == DF_FLAGS_FILTER_MODULE)
					{
						// this routine is slow, so we only use it if we know we are looking for a filtered module name.
						mod = detour_findmodule(_group->function_group[i].resolver.dllexport.dll_name);
					}
					else
					{
						if (GetModuleHandleExW(0, _group->function_group[i].resolver.dllexport.dll_name, &mod) == FALSE) {
							mod = NULL;
						}
					}

					if (mod == NULL) {
						break;
					}

					resolved_module = true;

					struct _ENUMEXPORTCTX
					{
						const char* name;
						void* proc;
					} ctx = { _group->function_group[i].resolver.dllexport.export_name, nullptr };

					// We dont use GetProcAddress() as it will call the modules init routine which is not what we want
					// as we want to apply our hooks as early as possable before any other modules can init. Otherwise
					// something like hte broland CRT will allocate with its own heap before we can hook it and then
					// later it will free on the wrong heap.
					//
					// Note: We are unable to process forwarded exports here.
					if (DetourEnumerateExports(
						mod,
						&ctx,
						[](_In_opt_ PVOID pContext,
							_In_ ULONG nOrdinal,
							_In_opt_ LPCSTR pszName,
							_In_opt_ PVOID pCode)->BOOL
						{
							if ((pContext != nullptr) && (pszName != nullptr))
							{
								auto ctx = (struct _ENUMEXPORTCTX*)pContext;

								if (strcmp(ctx->name, pszName) == 0)
								{
									ctx->proc = pCode;

									// stop enumerating...
									return FALSE;
								}
							}

							return TRUE;
						}
					) == FALSE) {
						break;
					}

					if ((ctx.proc != nullptr) && (_group->function_group[i].resolver.dllexport.callback != nullptr)) {
						ctx.proc = _group->function_group[i].resolver.dllexport.callback(ctx.proc);
					}

					if (ctx.proc == nullptr) {
						break;
					}

					*_group->function_group[i].ppPointerThunk = ctx.proc;
					*_group->function_group[i].ppPointerOrig = ctx.proc;

					resolved_function = true;
					break;
				}
				case DetourFunctionResolverType::ModuleEntrypoint:
				{
					/*if (_dllname_filter != nullptr)
					{
						break;
					}*/

					auto module_handle = _group->function_group[i].resolver.moduleentrypoint.handle;

					if (module_handle == NULL)
					{
						module_handle = GetModuleHandleW(NULL);
						if (module_handle == NULL) {
							break;
						}
					}

					resolved_module = true;

					if ((_group->function_group[i].resolver.flags & DF_FLAGS_ONLY_NATIVE) == DF_FLAGS_ONLY_NATIVE)
					{
						if (is_managed(module_handle)) {
							break;
						}
					}
					else if ((_group->function_group[i].resolver.flags & DF_FLAGS_ONLY_MANAGED) == DF_FLAGS_ONLY_MANAGED)
					{
						if (!is_managed(module_handle)) {
							break;
						}
					}

					auto proc = DetourGetEntryPoint(module_handle);
					if (proc == nullptr) {
						break;
					}

					*_group->function_group[i].ppPointerThunk = proc;
					*_group->function_group[i].ppPointerOrig = proc;

					resolved_function = true;
					break;
				}
				default:
				{
					DEBUGBREAK_PRINT("Error: unknown DetourFunctionResolverType in detour_apply");
					break;
				}
				} // switch (_group->function_group[i].resolver.type)

			} while (0);

			if (!resolved_module)
			{
				// if we do have an unknown module, we keep iterating this group for modules that are loaded.
				_group->function_group[i].resolver.flags |= DF_FLAGS_IGNORE;
			}
			else if (!resolved_function)
			{
				if ((_group->function_group[i].resolver.flags & DF_FLAGS_OPTIONAL) == DF_FLAGS_OPTIONAL) {
					_group->function_group[i].resolver.flags |= DF_FLAGS_IGNORE;
				}
				else {
					DEBUGBREAK_PRINT("Error: failed to resolve a non optional function.");
				}

				if ((_group->function_group[i].resolver.flags & DF_FLAGS_IGNORE) != DF_FLAGS_IGNORE) {
					break;
				}
			}
			else
			{
				// as we have resolved the module!function, clear the ignore flag (if set) so we can attach hook below.
				_group->function_group[i].resolver.flags &= ~DF_FLAGS_IGNORE;

				perform_transaction = true;
			}

		} // for (size_t i = 0; _group->function_group[i].pDetour != nullptr; i++)

		// if we disable winheap, we may require it by other groups (ie. borland)
		// while we dont need to install the hooks, we do need to access the Rtl Heap
		// functions, we resolve them here, then disable the group as instructed.
		if (_group->status == DetourGroupStatus::gsDisabledButResolve)
		{
			_group->status = DetourGroupStatus::gsDisabled;

			perform_transaction = false;

			success = true;
		}

		if (!perform_transaction) {
			break;
		}

	retry_transaction:

		if (DetourTransactionBegin() == NO_ERROR)
		{
			do
			{
				if (DetourUpdateThread(GetCurrentThread()) != NO_ERROR)
				{
					DEBUGBREAK_PRINT("Error: DetourUpdateThread");
					break;
				}

				if (_group->init != nullptr)
				{
					if (!_group->init())
					{
						DEBUGBREAK_PRINT("Error: detour group init()");
						break;
					}

					// clear init so we dont init a second time if the module unloads and then loads again.
					_group->init = nullptr;
				}

				success = true;

				for (size_t i = 0; _group->function_group[i].pDetour != nullptr; i++)
				{
					if ((_group->function_group[i].resolver.flags & DF_FLAGS_IGNORE) == DF_FLAGS_IGNORE) {
						continue;
					}

					DEBUGBREAK_ASSERT(_group->function_group[i].ppPointerThunk != nullptr);
					DEBUGBREAK_ASSERT(_group->function_group[i].ppPointerOrig != nullptr);
					DEBUGBREAK_ASSERT(*_group->function_group[i].ppPointerThunk != nullptr);
					DEBUGBREAK_ASSERT(*_group->function_group[i].ppPointerOrig != nullptr);
					DEBUGBREAK_ASSERT(_group->function_group[i].pDetour != nullptr);

					if (DetourAttach(_group->function_group[i].ppPointerThunk, _group->function_group[i].pDetour) != NO_ERROR)
					{
						// Detours may fail to attach if the target we want to hook is too small, it has to be >= 5 bytes
						// so Detours can place a JMP to our hook.

						if ((_group->function_group[i].resolver.flags & DF_FLAGS_OPTIONAL) != DF_FLAGS_OPTIONAL)
						{
							DEBUGBREAK_PRINT("Error: DetourAttach");

							success = false;
							break;
						}

						_group->function_group[i].resolver.flags |= DF_FLAGS_IGNORE;

						// we must abort the current transaction and try again (but this time we will ignore the 
						// optional function we jsut failed on).

						if (DetourTransactionAbort() != NO_ERROR)
						{
							DEBUGBREAK_PRINT("Error: DetourTransactionAbort");

							success = false;
							break;
						}

						goto retry_transaction;
					}

				} // for (size_t i = 0; _group->function_group[i].pDetour != nullptr; i++)

			} while (0);

			if (success)
			{
				if (DetourTransactionCommit() != NO_ERROR)
				{
					_group->status = DetourGroupStatus::gsDisabled;

					DEBUGBREAK_PRINT("Error: DetourTransactionCommit");

					success = false;
				}
				else
				{
					_group->status = DetourGroupStatus::gsActive;
				}
			}
			else
			{
				if (DetourTransactionAbort() != NO_ERROR) {
					DEBUGBREAK_PRINT("Error: DetourTransactionAbort");
				}
			}

		} // if (DetourTransactionBegin() == NO_ERROR)

	} while (0);

	return success;
}

void detour_dll_load_callback(const wchar_t* _name, void* _base, size_t _length)
{
	for (size_t i = 0; profiler_detours[i] != nullptr; i++) {
		detour_attach(profiler_detours[i], _name);
	}
}

bool detour_init(void)
{
	notification_add_dll_load_callback(detour_dll_load_callback);

	for (size_t i = 0; profiler_detours[i] != nullptr; i++) {
		detour_attach(profiler_detours[i], nullptr);
	}

	return true;
}

bool detour_cleanup(void)
{
	for (size_t i = 0; profiler_detours[i] != nullptr; i++) {
		detour_detach(profiler_detours[i]);
	}

	notification_remove_dll_load_callback(detour_dll_load_callback);

	return true;
}
