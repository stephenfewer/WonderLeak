#pragma once

bool ranges_init(void);

bool ranges_cleanup(void);

bool ranges_valid_self(uintptr_t _va);

bool ranges_valid_module(uintptr_t _va);

bool ranges_valid_xmemory(uintptr_t _va);

//void ranges_clear_module(uintptr_t _base, size_t _sz);

//void ranges_clear_xmemory(uintptr_t _base, size_t _sz);

void ranges_set_module(HMODULE _base);

void ranges_set_xmemory(uintptr_t _base, size_t _sz);

void ranges_set_module(uintptr_t _base, size_t _sz);
