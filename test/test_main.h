#pragma once

#define TESTCASE_EXPORT			extern "C" __declspec(dllexport) 
#define TESTCASE_API			__cdecl

typedef void (TESTCASE_API* TESTCASE)(void);

typedef struct _TESTCASE_ARRAY
{
	TESTCASE testcase;

	const char* name;

} TESTCASE_ARRAY;

#define TC(T)		{T, # T }
#define TC_END		{nullptr, nullptr}

#define __WIDE(x)   L##x
#define _WIDE(x)    __WIDE(x)

#if defined(__BORLANDC__)
#define _vfprintf_l(S,F,L,A)        vfprintf((S),(F),(A))
#define _vfwprintf_l(S,F,L,A)       vfwprintf((S),(F),(A))
#endif

void _release_wassert(const wchar_t* _Message, const wchar_t* _File, unsigned _Line);

#define RELEASE_ASSERT(expression) (void)( (!!(expression)) || (_release_wassert(_WIDE(#expression), _WIDE(__FILE__), (unsigned)(__LINE__)), 0) )

void log(FILE* _stream, const char* _format, ...);
void log(FILE* _stream, const wchar_t* _format, ...);

extern "C" const TESTCASE_ARRAY testcases[];
extern "C" bool verbose;
extern "C" const char* test_exe_path;