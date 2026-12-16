#pragma once

typedef void(__cdecl* NOTIFICATION_DLL_LOAD_CALLBACK)(const wchar_t* _name, void* _base, size_t _length);

bool notification_init(void);

bool notification_cleanup(void);

bool notification_add_dll_load_callback(NOTIFICATION_DLL_LOAD_CALLBACK _callback);

bool notification_remove_dll_load_callback(NOTIFICATION_DLL_LOAD_CALLBACK _callback);