#pragma once

#include <condition_variable>

extern "C" uint32_t hosted_main_tid;

class HostedPipeClient
{
public:

	explicit HostedPipeClient(const std::string& _pipe_name);

	~HostedPipeClient(void);

	HostedPipeClient(const HostedPipeClient& _other) = default; // default copy constructor.

	HostedPipeClient& operator=(const HostedPipeClient& _other) = default; // default copy operator.

	HostedPipeClient(HostedPipeClient&& _other) = default; // default move constructor

	HostedPipeClient& operator=(HostedPipeClient&& _other) = default; // default move operator

	bool connect(void);

	bool sendMessage(const std::string& _message);
	std::string takeCommand();

protected:
	
	void pipeThread(void);

	bool readBuffer(uint8_t* data, size_t length);

	bool writeBuffer(uint8_t* data, size_t length);

	HANDLE pipe_in_handle;

	HANDLE pipe_out_handle;

	std::string pipe_name;

	std::thread thread;
	std::mutex write_mutex;
	std::mutex command_mutex;
	std::condition_variable command_taken;
	std::string pending_command;
	bool stopping = false;
};

bool hosted_init(uint32_t _main_tid, const std::string& _pipe_name);

bool hosted_cleanup(void);
void hosted_poll();

enum class LogLevel;

void hosted_log(LogLevel _level, const char* _text);

void hosted_open(const std::string& _path, uint32_t _lineno);
