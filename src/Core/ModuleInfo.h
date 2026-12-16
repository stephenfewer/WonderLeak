#pragma once

#include "Symbols.h"

#define LABEL_HINT_UNKNOWN_MODULE				"Unknown Module"
#define LABEL_HINT_EXTERNAL_MODULE				"External Module"
#define LABEL_MODULE_EXTERNAL					"(External Modules)"

enum ModuleMode : int {
	mmUnknown = 0, 
	mmNative32, mmNative64,
	mmManaged32, mmManaged64,
	mmMixed32, mmMixed64,
	mmMAX 
};

class ModuleInfo
{
public:

	uint64_t base;

	uint64_t size;

	size_t bits;

	std::string path;

	std::string name;

	ModuleMode mode;

	std::shared_ptr<Symbols> symbols;

	bool external;

	ModuleInfo(void);

	ModuleInfo(uint64_t _base, const std::string& _mod_path);

	ModuleInfo(const ModuleInfo& _other) = default; // default copy constructor

	ModuleInfo& operator=(const ModuleInfo& _other) = default; // default copy operator

	ModuleInfo(ModuleInfo&& _other) = default; // default move constructor

	ModuleInfo& operator=(ModuleInfo&& _other) = default; // default move operator

	bool operator==(const ModuleInfo& _other) const;

	bool operator!=(const ModuleInfo& _other) const;

	const char* getModuleModeName(void);

	bool build(void);

#if defined(WONDERLEAK_CORE)
	NLOHMANN_DEFINE_TYPE_INTRUSIVE(ModuleInfo, base, size, bits, path, name, mode, symbols, external);
#endif

};
