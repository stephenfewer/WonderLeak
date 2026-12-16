#include "pch.h"

#ifdef _DEBUG
#if !defined(WONDERLEAK_GUI) && !defined(WONDERLEAK_CLI) && !defined(WONDERLEAK_TESTS)

void _debug_printf(const char* msg, ...)
{
	va_list ap;

	char text[4096] = { 0 };

	va_start(ap, msg);

	vsnprintf_s(text, ARRAYSIZE(text) - 1, msg, ap);

	va_end(ap);

	OutputDebugStringA(text);
}

void _debug_wprintf(const wchar_t* msg, ...)
{
	va_list ap;

	wchar_t text[4096] = { 0 };

	va_start(ap, msg);

	_vsnwprintf_s(text, ARRAYSIZE(text) - 1, msg, ap);

	va_end(ap);

	OutputDebugStringW(text);
}

#endif
#endif