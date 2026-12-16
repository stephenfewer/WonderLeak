#pragma once

#include "../Core/Session.h" // SESSION_DEBUG_OPTIONS
#include "../WonderLeak.h" // WonderLeakConfigOptions

class NewSessionConfig
{
public:

	std::string target_application;
	std::string command_line;
	std::string working_directory;
	std::string enviroment_variables;

	WonderLeakConfigOptions options;

#ifdef SESSION_DEBUG_OPTIONS
	SessionDebugOptions debug_options;
#endif

	NewSessionConfig(void);

	NewSessionConfig(const NewSessionConfig& _other) = default; // default copy constructor.

	NewSessionConfig& operator=(const NewSessionConfig& _other) = default; // default copy operator.

	NewSessionConfig(NewSessionConfig&& _other) = default; // default move constructor

	NewSessionConfig& operator=(NewSessionConfig&& _other) = default; // default move operator

	void reset(void);

	void save(void);

	void validate(void);

	const char* getError(void);

	bool isValid(void);

protected:

	const char* error;

	bool valid;
};