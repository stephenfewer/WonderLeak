#include "../Common/pch.h"
#include "hosted.h"
#include "../Common/Util.h"
#include "NewSessionConfig.h"
#include "gui.h"

uint32_t hosted_main_tid = 0;
static constexpr int32_t maximum_hosted_message_size =
	16 * 1024 * 1024;

HostedPipeClient::HostedPipeClient(const std::string& _pipe_name) :
	pipe_in_handle(INVALID_HANDLE_VALUE),
	pipe_out_handle(INVALID_HANDLE_VALUE),
	pipe_name(_pipe_name) {}

HostedPipeClient::~HostedPipeClient(void)
{
	if (this->thread.joinable())
	{
		{
			std::lock_guard<std::mutex> guard(command_mutex);
			stopping = true;
		}
		command_taken.notify_one();
		// The reader may be between checking the flag and starting a
		// synchronous read. Cancel until it exits, then release the handles.
		auto reader = this->thread.native_handle();
		while (WaitForSingleObject(reader, 10) == WAIT_TIMEOUT) {
			CancelSynchronousIo(reader);
		}
		this->thread.join();
	}

	if (this->pipe_in_handle != INVALID_HANDLE_VALUE)
	{
		CloseHandle(this->pipe_in_handle);

		this->pipe_in_handle = INVALID_HANDLE_VALUE;
	}

	if (this->pipe_out_handle != INVALID_HANDLE_VALUE)
	{
		CloseHandle(this->pipe_out_handle);

		this->pipe_out_handle = INVALID_HANDLE_VALUE;
	}

}

bool HostedPipeClient::connect(void)
{
	if (this->pipe_name.empty() || this->pipe_name.size() > 64 ||
		!std::all_of(
			this->pipe_name.begin(),
			this->pipe_name.end(),
			[](unsigned char _character)->bool
			{
				return (_character >= '0' && _character <= '9') ||
					(_character >= 'A' && _character <= 'Z') ||
					(_character >= 'a' && _character <= 'z') ||
					_character == '-' ||
					_character == '_';
			}
		)) {
		return false;
	}

	auto pipe_in_path = Util::wstring_format(L"\\\\.\\pipe\\%s_%s_out", _T(APPLICATION_TITLE), Util::string2wstring(this->pipe_name).c_str());

	auto pipe_out_path = Util::wstring_format(L"\\\\.\\pipe\\%s_%s_in", _T(APPLICATION_TITLE), Util::string2wstring(this->pipe_name).c_str());

	auto conn = [](const std::wstring& _pipe_path, DWORD _access)->HANDLE
	{
		HANDLE pipe_handle = INVALID_HANDLE_VALUE;

		while (true)
		{
			pipe_handle = CreateFileW(_pipe_path.c_str(), _access, 0, nullptr, OPEN_EXISTING, 0, NULL);

			// break if the pipe handle is valid.
			if (pipe_handle != INVALID_HANDLE_VALUE) {
				break;
			}

			// exit if an error other than ERROR_PIPE_BUSY occurs.
			if (GetLastError() != ERROR_PIPE_BUSY) {
				break;
			}

			// all pipe instances are busy, so wait for 1 second.
			if (WaitNamedPipeW(_pipe_path.c_str(), NMPWAIT_USE_DEFAULT_WAIT) == FALSE) {
				break;
			}
		}

		return pipe_handle;
	};

	this->pipe_in_handle = conn(pipe_in_path, GENERIC_READ);

	this->pipe_out_handle = conn(pipe_out_path, GENERIC_WRITE);

	if (this->pipe_in_handle == INVALID_HANDLE_VALUE || this->pipe_out_handle == INVALID_HANDLE_VALUE) {
		return false;
	}
	this->thread = std::thread(&HostedPipeClient::pipeThread, this);
	return true;
}

void HostedPipeClient::pipeThread(void)
{
	while (true)
	{
		int32_t length = 0;

		if (!this->readBuffer((uint8_t*)&length, sizeof(int32_t)))
		{
			PostThreadMessageW(hosted_main_tid, WM_QUIT, 0, 0);
			break;
		}

		if (length <= 0 || length > maximum_hosted_message_size)
		{
			PostThreadMessageW(hosted_main_tid, WM_QUIT, 0, 0);
			break;
		}

		std::string data(length, '\0');
		if (!this->readBuffer(reinterpret_cast<uint8_t*>(data.data()), length))
		{
			PostThreadMessageW(hosted_main_tid, WM_QUIT, 0, 0);
			break;
		}

		// Only the render thread may open dialogs or focus ImGui windows.
		// Hold at most one command while it is busy.
		std::unique_lock<std::mutex> guard(command_mutex);
		pending_command = std::move(data);
		command_taken.wait(guard, [this] { return stopping || pending_command.empty(); });
		if (stopping) {
			return;
		}
	}
}

std::string HostedPipeClient::takeCommand()
{
	std::string command;
	{
		std::lock_guard<std::mutex> guard(command_mutex);
		command.swap(pending_command);
	}
	if (!command.empty()) {
		command_taken.notify_one();
	}
	return command;
}

static std::unique_ptr<HostedPipeClient> hosted_pipe_client;

void hosted_poll()
{
	if (!hosted_pipe_client) {
		return;
	}
	const auto json_buffer = hosted_pipe_client->takeCommand();
	if (json_buffer.empty()) {
		return;
	}
	try
	{
		auto json = nlohmann::json::parse(json_buffer);

		std::string cmd = json["Command"];

		if (cmd == "NewSessionCustom")
		{
			std::shared_ptr<NewSessionConfig> new_session_config = std::make_shared<NewSessionConfig>();

			auto& json_session = json["NewSessionCustom"];

			new_session_config->target_application = json_session["Target"];

			new_session_config->command_line = json_session["Arguments"];

			new_session_config->working_directory = json_session["Directory"];

			new_session_config->enviroment_variables = json_session["Environment"];

			new_session_config->validate();

			gui_show_new_session(new_session_config);
		}
		else if (cmd == "NewSessionDefault")
		{
			gui_show_new_session(nullptr);
		}
		else if (cmd == "Settings")
		{
			gui_show_settings();
		}
		else if (cmd == "Open")
		{
			gui_show_open(NULL);
		}
		else if (cmd == "Save")
		{
			gui_show_save(NULL);
		}
		else if (cmd == "SaveAs")
		{
			gui_show_saveas(NULL);
		}
		else if (cmd == "Help")
		{
			gui_show_help();
		}
		else if (cmd == "About")
		{
			gui_show_about();
		}
		else if (cmd == "Theme")
		{
			auto& json_colors= json["Theme"]["Colors"];

			std::map<std::string, uint32_t> colors;

			for (auto& [key, value] : json_colors.items())
			{
				if (!value.is_number()) {
					continue;
				}

				colors[key] = value;
			}

			gui_hosted_theme(colors);
		}
	}
	catch (const nlohmann::json::exception&) {}
}

bool HostedPipeClient::sendMessage(const std::string& _message)
{
	bool success = false;

	do
	{
		if (_message.empty()) {
			BREAK_ASSERT;
		}

		if (_message.size() >
			static_cast<size_t>(maximum_hosted_message_size)) {
			BREAK_ASSERT;
		}

		auto length = static_cast<int32_t>(_message.size());

		// All profiled sessions and source navigation share this byte stream.
		std::lock_guard<std::mutex> guard(write_mutex);
		if (!this->writeBuffer((uint8_t*)&length, sizeof(int32_t))) {
			break;
		}

		if (!this->writeBuffer((uint8_t*)_message.c_str(), length)) {
			break;
		}

		success = true;

	} while (0);

	return success;
}

bool HostedPipeClient::readBuffer(uint8_t* data, size_t length)
{
	if (this->pipe_in_handle == INVALID_HANDLE_VALUE) {
		return false;
	}

	size_t offset = 0;

	DWORD read = 0;

	while (length > 0)
	{
		auto read_size =
			static_cast<DWORD>(min(length, (size_t)MAXDWORD));
		if (ReadFile(
				this->pipe_in_handle,
				data + offset,
				read_size,
				&read,
				nullptr
			) == FALSE ||
			read == 0) {
			break;
		}

		length -= read;

		offset += read;
	}

	return (length == 0);
}

bool HostedPipeClient::writeBuffer(uint8_t* data, size_t length)
{
	if (this->pipe_out_handle == INVALID_HANDLE_VALUE) {
		return false;
	}

	size_t offset = 0;

	DWORD written = 0;

	while (offset < length)
	{
		auto write_size = static_cast<DWORD>(
			min(length - offset, (size_t)MAXDWORD)
		);
		if (WriteFile(
				this->pipe_out_handle,
				data + offset,
				write_size,
				&written,
				nullptr
			) == FALSE ||
			written == 0) {
			return false;
		}

		offset += written;
	}

	return true;
}

//
//
//

bool hosted_init(uint32_t _main_tid, const std::string& _pipe_name)
{
	hosted_main_tid = _main_tid;

	hosted_pipe_client = std::make_unique<HostedPipeClient>(_pipe_name);

	if (!hosted_pipe_client->connect()) {
		return false;
	}

	return true;
}

bool hosted_cleanup(void)
{
	hosted_pipe_client.reset();

	return true;
}

void hosted_log(LogLevel _level, const char* _text)
{
	if (hosted_pipe_client == nullptr || _text == nullptr) {
		return;
	}

	auto json = std::make_unique<nlohmann::json>();

	(*json)["Command"] = "Log";

	(*json)["Log"]["Level"] = _level;

	(*json)["Log"]["Text"] = std::string(_text);

	hosted_pipe_client->sendMessage(json->dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
}

void hosted_open(const std::string& _path, uint32_t _lineno)
{
	if (hosted_pipe_client == nullptr) {
		return;
	}

	auto json = std::make_unique<nlohmann::json>();

	(*json)["Command"] = "Open";

	(*json)["Open"]["Path"] = _path;

	(*json)["Open"]["Line"] = _lineno;

	hosted_pipe_client->sendMessage(json->dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
}
