#include "../Common/pch.h"
#include "../Common/Util_Base.h"
#include "clr.h"
#include "api.h"
#include "hook.h"
#include "snapshot.h"

#include <coreclr/inc/corhdr.h> // .\lib\dotnet\runtime\src\coreclr\inc\corhdr.h
#include <coreclr/pal/prebuilt/inc/xclrdata.h> // .\lib\dotnet\runtime\src\coreclr\pal\prebuilt\inc\xclrdata.h

// .\lib\dotnet\runtime\src\src\coreclr\pal\prebuilt\idl\xclrdata_i.cpp
const IID IID_IXCLRDataProcess = { 0x5c552ab6, 0xfc09, 0x4cb3, { 0x8e, 0x36, 0x22, 0xfa, 0x03, 0xc7, 0x98, 0xb7 } };

class WonderLeakCLRDataTarget : public ICLRDataTarget
{
public:
	volatile ULONG ref_count;

	WonderLeakCLRDataTarget() : ref_count(1) { }

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, PVOID* ppvObject)
	{
		if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, __uuidof(ICLRDataTarget)))
		{
			this->AddRef();
			*ppvObject = this;
			return S_OK;
		}

		*ppvObject = nullptr;

		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef(void)
	{
		return InterlockedIncrement(&this->ref_count);
	}

	ULONG STDMETHODCALLTYPE Release(void)
	{
		auto result = InterlockedDecrement(&this->ref_count);
		if (result == 0) {
			delete this;
		}

		return result;
	}

	virtual HRESULT STDMETHODCALLTYPE GetMachineType(ULONG32* machineType)
	{
		if (machineType == nullptr) {
			return E_FAIL;
		}

#ifdef _WIN64
		* machineType = IMAGE_FILE_MACHINE_AMD64;
#else
		* machineType = IMAGE_FILE_MACHINE_I386;
#endif
		return S_OK;
	}

	virtual HRESULT STDMETHODCALLTYPE GetPointerSize(ULONG32* pointerSize)
	{
		if (pointerSize == nullptr) {
			return E_FAIL;
		}

		*pointerSize = sizeof(ULONG_PTR);

		return S_OK;
	}

	virtual HRESULT STDMETHODCALLTYPE GetImageBase(LPCWSTR imagePath, CLRDATA_ADDRESS* baseAddress)
	{
		if (baseAddress != nullptr)
		{
			HMODULE mod = nullptr;

			if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, imagePath, &mod) != FALSE)
			{
				*baseAddress = (CLRDATA_ADDRESS)mod;

				return S_OK;
			}
		}

		return E_FAIL;
	}

	virtual HRESULT STDMETHODCALLTYPE ReadVirtual(CLRDATA_ADDRESS address, BYTE* buffer, ULONG32 bytesRequested, ULONG32* bytesRead)
	{
		__try
		{
			memcpy(buffer, (void*)address, bytesRequested);
		}
		__except (EXCEPTION_EXECUTE_HANDLER) {
			return E_FAIL;
		}

		if (bytesRead != nullptr) {
			*bytesRead = bytesRequested;
		}

		return S_OK;
	}

	virtual HRESULT STDMETHODCALLTYPE WriteVirtual(CLRDATA_ADDRESS address, BYTE* buffer, ULONG32 bytesRequested, ULONG32* bytesWritten)
	{
		return E_NOTIMPL;
	}

	virtual HRESULT STDMETHODCALLTYPE GetTLSValue(ULONG32 threadID, ULONG32 index, CLRDATA_ADDRESS* value)
	{
		return E_NOTIMPL;
	}

	virtual HRESULT STDMETHODCALLTYPE SetTLSValue(ULONG32 threadID, ULONG32 index, CLRDATA_ADDRESS value)
	{
		return E_NOTIMPL;
	}

	virtual HRESULT STDMETHODCALLTYPE GetCurrentThreadID(ULONG32* threadID)
	{
		return E_NOTIMPL;
	}

	virtual HRESULT STDMETHODCALLTYPE GetThreadContext(ULONG32 threadID, ULONG32 contextFlags, ULONG32 contextSize, BYTE* context)
	{
		return E_NOTIMPL;
	}

	virtual HRESULT STDMETHODCALLTYPE SetThreadContext(ULONG32 threadID, ULONG32 contextSize, BYTE* context)
	{
		return E_NOTIMPL;
	}

	virtual HRESULT STDMETHODCALLTYPE Request(ULONG32 reqCode, ULONG32 inBufferSize, BYTE* inBuffer, ULONG32 outBufferSize, BYTE* outBuffer)
	{
		return E_NOTIMPL;
	}
};

WonderLeakCLRDataTarget* clr_data_target = nullptr;

IXCLRDataProcess* clr_data_process = nullptr;

void clr_worker_resolve(void* _va)
{
	do
	{
		if (_va == nullptr) {
			break;
		}

		if (clr_data_process == nullptr) {
			break;
		}

		CLRDATA_ADDRESS displacement = 0;

		ULONG32 name_sz = 0;

		wchar_t name_buffW[256] = { 0 };

		auto res = clr_data_process->GetRuntimeNameByAddress(
			(CLRDATA_ADDRESS)_va,
			0,
			ARRAYSIZE(name_buffW),
			&name_sz,
			name_buffW,
			&displacement
		);
		if (res != S_OK)
		{
			if (res != S_FALSE) {
				break;
			}

			if (name_sz == 0) {
				break;
			}

			auto bufW = std::make_unique<wchar_t[]>(name_sz);

			if (clr_data_process->GetRuntimeNameByAddress(
				(CLRDATA_ADDRESS)_va,
				0,
				name_sz,
				&name_sz,
				bufW.get(),
				&displacement
			) != S_OK) {
				break;
			}

			if (!ipc_send_symbolname((uint8_t*)_va, bufW.get(), name_sz, displacement)) {
				break;
			}
		}
		else
		{
			if (!ipc_send_symbolname((uint8_t*)_va, name_buffW, name_sz, displacement)) {
				break;
			}
		}

	} while (0);
}

HANDLE clr_worker_thread_handle = NULL;

HANDLE clr_worker_event_handle = NULL;

CRITICAL_SECTION clr_cs;

// XXX: is a list the best choice here? its handy to pop_front in the worker thread, but we alloc every emplace_back.
std::list<void*>* clr_resolve_work;

std::unordered_set<void*>* clr_resolved_set;

static std::atomic<bool> clr_started = false;
static std::atomic<bool> clr_ready = false;
std::atomic<bool> clr_worker_thread_running = false;

DWORD WINAPI clr_worker_thread(LPVOID _param)
{
	while (clr_worker_thread_running)
	{
		{
			SnapshotWait wait;
			if (WaitForSingleObject(clr_worker_event_handle, INFINITE) != WAIT_OBJECT_0) {
				break;
			}
		}

		while (true)
		{
			EnterCriticalSection(&clr_cs);

			if (clr_resolve_work->empty())
			{
				if (ResetEvent(clr_worker_event_handle) == FALSE) {
					clr_worker_thread_running = false;
				}

				LeaveCriticalSection(&clr_cs);
				break;
			}

			auto va = clr_resolve_work->front();

			clr_resolve_work->pop_front();

			LeaveCriticalSection(&clr_cs);

			clr_worker_resolve(va);
		}
	}

	return EXITCODE_SUCCESS;
}

// hook_internal.cpp will intercept ntdll!LdrLoadDll and call clr_init() after the CRL library successfully loads.
bool clr_init(void)
{
	// Loading the runtime can itself cause further loader notifications.
	if (clr_started.exchange(true)) {
		return clr_ready.load();
	}

	bool success = false;

	do
	{
		InitializeCriticalSection(&clr_cs);

		DEBUGBREAK_ASSERT(clr_data_process == nullptr);

		HMODULE clr_module = nullptr;

		if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, L"clr.dll", &clr_module) == FALSE)
		{
			if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, L"coreclr.dll", &clr_module) == FALSE) {
				break;
			}
		}

		std::string path;

		if (!Util::getModulePath(clr_module, path)) {
			break;
		}

		auto pos = path.find_last_of('\\');
		if (pos == std::string::npos) {
			break;
		}

		path = path.substr(0, pos + 1);

		// Load the COR data access component (DAC)...
		auto mscordac_module = LoadLibraryExW(
			Util::string2wstring(path + "mscordacwks.dll").c_str(),
			nullptr,
			LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
				LOAD_LIBRARY_SEARCH_SYSTEM32
		);
		if (mscordac_module == nullptr)
		{
			mscordac_module = LoadLibraryExW(
				Util::string2wstring(
					path + "mscordaccore.dll"
				).c_str(),
				nullptr,
				LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
					LOAD_LIBRARY_SEARCH_SYSTEM32
			);
			if (mscordac_module == nullptr) {
				break;
			}
		}

		auto pCLRDataCreateInstance = (PFN_CLRDataCreateInstance)GetProcAddress(mscordac_module, "CLRDataCreateInstance");
		if (pCLRDataCreateInstance == nullptr) {
			break;
		}

		DEBUGBREAK_ASSERT(clr_data_target == nullptr);

		clr_data_target = new (std::nothrow) WonderLeakCLRDataTarget();
		if (clr_data_target == nullptr) {
			break;
		}

		if (pCLRDataCreateInstance(IID_IXCLRDataProcess, clr_data_target, (void**)&clr_data_process) != S_OK) {
			break;
		}

		if (clr_data_process == nullptr) {
			break;
		}

		clr_resolve_work = new (std::nothrow) std::list<void*>;
		if (clr_resolve_work == nullptr) {
			break;
		}

		clr_resolved_set = new (std::nothrow) std::unordered_set<void*>;
		if (clr_resolved_set == nullptr) {
			break;
		}

		clr_worker_event_handle = CreateEventW(NULL, TRUE, FALSE, nullptr);
		if (clr_worker_event_handle == NULL) {
			break;
		}

		DWORD clr_worker_tid = 0;

		clr_worker_thread_running = true;
		clr_worker_thread_handle = CreateThread(NULL, 0, clr_worker_thread, nullptr, 0, &clr_worker_tid);
		if (clr_worker_thread_handle == NULL) {
			break;
		}

		if (WonderLeakAPI_SetThreadNameW(_T(APPLICATION_TITLE) L" CLR JIT Symbol Resolver", clr_worker_tid) != EXITCODE_SUCCESS) {
			break;
		}

		clr_ready = true;
		success = true;

	} while (0);

	if (!success) {
		clr_cleanup();
	}

	return success;
}

bool clr_cleanup(void)
{
	// Native targets never initialized the critical section.
	if (!clr_started) {
		return true;
	}

	clr_ready = false;
	clr_worker_thread_running = false;

	if (clr_worker_thread_handle != NULL)
	{
		if (clr_worker_event_handle != NULL)
		{
			// A worker terminated by process teardown may still own clr_cs.
			SetEvent(clr_worker_event_handle);
		}

		WaitForSingleObject(clr_worker_thread_handle, INFINITE);

		CloseHandle(clr_worker_thread_handle);

		clr_worker_thread_handle = NULL;
	}

	if (clr_worker_event_handle != NULL)
	{
		CloseHandle(clr_worker_event_handle);

		clr_worker_event_handle = NULL;
	}

	if (clr_resolved_set != nullptr)
	{
		delete clr_resolved_set;

		clr_resolved_set = nullptr;
	}

	if (clr_resolve_work != nullptr)
	{
		delete clr_resolve_work;

		clr_resolve_work = nullptr;
	}

	if (clr_data_process != nullptr)
	{
		clr_data_process->Release();

		clr_data_process = nullptr;
	}

	if (clr_data_target != nullptr)
	{
		clr_data_target->Release();

		clr_data_target = nullptr;
	}

	DeleteCriticalSection(&clr_cs);
	clr_started = false;

	return true;
}

void clr_resolve(void* _va)
{
	if (_va == nullptr || !clr_ready) {
		return;
	}

	// We push to VA to resolve to a queue and resolve in a thread, this allows
	// the current thread to continue quickly, however the JIT code may no longer be
	// present by the time the thread tries to resolve the VA. If we see this happen
	// we can always try resolving here and loose the thread worker.

	EnterCriticalSection(&clr_cs);

	if (clr_resolved_set->find(_va) == clr_resolved_set->end())
	{
		clr_resolved_set->insert(_va);

		if (clr_resolve_work->empty()) {
			SetEvent(clr_worker_event_handle);
		}

		clr_resolve_work->emplace_back(_va);
	}

	LeaveCriticalSection(&clr_cs);
}
