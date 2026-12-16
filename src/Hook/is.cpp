#include "../Common/pch.h"
#include "is.h"

bool is_managed(HMODULE _module_handle)
{
	do
	{
		auto dos_header = (IMAGE_DOS_HEADER*)_module_handle;
		if (dos_header == nullptr) {
			BREAK_ASSERT;
		}

		if (dos_header->e_magic != IMAGE_DOS_SIGNATURE) {
			BREAK_ASSERT;
		}

		typedef struct _IMAGE_NT_HEADERS_BEGIN {
			DWORD Signature;
			IMAGE_FILE_HEADER FileHeader;
		} IMAGE_NT_HEADERS_BEGIN;

		static_assert(offsetof(IMAGE_NT_HEADERS32, OptionalHeader) == offsetof(IMAGE_NT_HEADERS64, OptionalHeader), "offsetof OptionalHeader msut be the same for 32 and 64 bit");

		static constexpr auto optionalheader_offset = offsetof(IMAGE_NT_HEADERS32, OptionalHeader);

		auto nt_headers = (IMAGE_NT_HEADERS_BEGIN*)(((uint8_t*)_module_handle) + dos_header->e_lfanew);

		if (nt_headers->Signature != IMAGE_NT_SIGNATURE) {
			BREAK_ASSERT;
		}

		IMAGE_DATA_DIRECTORY* cor_directory = nullptr;

		if (nt_headers->FileHeader.Machine == IMAGE_FILE_MACHINE_I386)
		{
			auto optional_header32 = (IMAGE_OPTIONAL_HEADER32*)(((uint8_t*)nt_headers) + optionalheader_offset);
			if (optional_header32->Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
				BREAK_ASSERT;
			}

			cor_directory = &optional_header32->DataDirectory[IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR];
		}
		else if (nt_headers->FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64)
		{
			auto optional_header64 = (IMAGE_OPTIONAL_HEADER64*)(((uint8_t*)nt_headers) + optionalheader_offset);
			if (optional_header64->Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
				BREAK_ASSERT;
			}

			cor_directory = &optional_header64->DataDirectory[IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR];
		}

		if (cor_directory == nullptr) {
			break;
		}

		if (cor_directory->Size < sizeof(IMAGE_COR20_HEADER)) {
			break;
		}

		if (cor_directory->VirtualAddress == 0) {
			break;
		}

		auto cor2_header = (IMAGE_COR20_HEADER*)(((uint8_t*)_module_handle) + cor_directory->VirtualAddress);
		if (cor2_header == nullptr) {
			break;
		}

		if (cor2_header->MajorRuntimeVersion != COR_VERSION_MAJOR_V2) {
			break;
		}

		return true;

	} while (0);

	return false;
}

// We dont use VersionHelpers.h as VerifyVersionInfoW() is subject to the manifest specifying what os to report
// We use ntdll!RtlVerifyVersionInfo to get the actual underlying OD version, regardless of any manifest being used. 
// C:\Program Files (x86)\Windows Kits\10\Include\10.0.19041.0\um\VersionHelpers.h
bool is_windowsversionorgreater(WORD wMajorVersion, WORD wMinorVersion, WORD wServicePackMajor)
{
	typedef NTSTATUS(WINAPI* RTLVERIFYVERSIONINFO)(PRTL_OSVERSIONINFOEXW VersionInfo, ULONG TypeMask, ULONGLONG ConditionMask);

	static RTLVERIFYVERSIONINFO pRtlVerifyVersionInfo = nullptr;

	if (pRtlVerifyVersionInfo == nullptr)
	{
		auto ntdll = GetModuleHandleW(L"ntdll.dll");
		if (ntdll == NULL) {
			return false;
		}

		// Note: This is available in Windows 2000 and above.
		pRtlVerifyVersionInfo = (RTLVERIFYVERSIONINFO)GetProcAddress(ntdll, "RtlVerifyVersionInfo");
		if (pRtlVerifyVersionInfo == nullptr) {
			return false;
		}
	}

	RTL_OSVERSIONINFOEXW osvi = { 0 };

	osvi.dwOSVersionInfoSize = sizeof(RTL_OSVERSIONINFOEXW);

	auto dwlConditionMask = VerSetConditionMask(
		VerSetConditionMask(
			VerSetConditionMask(
				0,
				VER_MAJORVERSION,
				VER_GREATER_EQUAL
			),
			VER_MINORVERSION,
			VER_GREATER_EQUAL
		),
		VER_SERVICEPACKMAJOR,
		VER_GREATER_EQUAL
	);

	osvi.dwMajorVersion = wMajorVersion;
	osvi.dwMinorVersion = wMinorVersion;
	osvi.wServicePackMajor = wServicePackMajor;

	return NT_SUCCESS(pRtlVerifyVersionInfo(&osvi, VER_MAJORVERSION | VER_MINORVERSION | VER_SERVICEPACKMAJOR, dwlConditionMask));
}

bool is_windows10orgreater(void)
{
	return is_windowsversionorgreater(HIBYTE(_WIN32_WINNT_WINTHRESHOLD), LOBYTE(_WIN32_WINNT_WINTHRESHOLD), 0);
}
