#include "../Common/pch.h"
#include "NewSessionConfig.h"
#include "../Core/Settings.h"

NewSessionConfig::NewSessionConfig(void)
{
	this->reset();
}

void NewSessionConfig::reset(void)
{
	this->error = "";
	this->valid = true;

#ifdef SESSION_DEBUG_OPTIONS
	this->debug_options = SessionDebugOptions();
#endif

	auto& settings = Settings::get();

	this->target_application = settings.getUILastSessionTargetApplication();
	this->command_line = settings.getUILastSessionCommandLine();
	this->working_directory = settings.getUILastSessionWorkingDirectory();
	this->enviroment_variables = settings.getUILastSessionEnviromentVariables();

	this->options.backtrace_max = settings.getUILastSessionOptionsCallStackMax();
	this->options.memory_leak_data_maxsz = settings.getUILastSessionOptionsMemoryDataSize();
	this->options.snapshot_on_termination = settings.getUILastSessionOptionsSnapshotOnTermination();
	this->options.ignore_dllload_allocations = settings.getUILastSessionOptionsIgnoreDllLoadAllocations();

	this->validate();
}

void NewSessionConfig::save(void)
{
	auto& settings = Settings::get();

	settings.addUIRecentTargetFile(this->target_application);
	settings.addUIRecentTargetCommandLine(this->command_line);
	settings.addUIRecentTargetDirectory(this->working_directory);
	settings.addUIRecentTargetEnviroment(this->enviroment_variables);

	settings.setUILastSessionTargetApplication(this->target_application);
	settings.setUILastSessionCommandLine(this->command_line);
	settings.setUILastSessionWorkingDirectory(this->working_directory);
	settings.setUILastSessionEnviromentVariables(this->enviroment_variables);

	settings.setUILastSessionOptionsCallStackMax(this->options.backtrace_max);
	settings.setUILastSessionOptionsMemoryDataSize(this->options.memory_leak_data_maxsz);
	settings.setUILastSessionOptionsSnapshotOnTermination(this->options.snapshot_on_termination);
	settings.setUILastSessionOptionsIgnoreDllLoadAllocations(this->options.ignore_dllload_allocations);
}

void NewSessionConfig::validate(void)
{
	this->error = "";
	this->valid = true;

	auto& settings = Settings::get();

	VALIDATE_SETTING(settings.validateUILastSessionTargetApplication(this->target_application), "Invalid target application");
	VALIDATE_SETTING(settings.validateUILastSessionCommandLine(this->command_line), "Invalid command line");
	VALIDATE_SETTING(settings.validateUILastSessionWorkingDirectory(this->working_directory), "Invalid working directory");
	VALIDATE_SETTING(settings.validateUILastSessionEnviromentVariables(this->enviroment_variables), "Invalid enviroment variables");

	VALIDATE_SETTING(settings.validateUILastSessionOptionsCallStackMax(this->options.backtrace_max), "Invalid call stack max");
	VALIDATE_SETTING(settings.validateUILastSessionOptionsMemoryDataSize(this->options.memory_leak_data_maxsz), "Invalid memory data size");
	VALIDATE_SETTING(settings.validateUILastSessionOptionsSnapshotOnTermination(this->options.snapshot_on_termination), "Invalid snapshot on termination");
	VALIDATE_SETTING(settings.validateUILastSessionOptionsIgnoreDllLoadAllocations(this->options.ignore_dllload_allocations), "Invalid ignore dll load allocations");
}

const char* NewSessionConfig::getError(void)
{
	return this->error;
}

bool NewSessionConfig::isValid(void)
{
	return this->valid;
}