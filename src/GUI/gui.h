#pragma once

enum class LogLevel;

class Session;

class NewSessionConfig;

void gui_init(HWND _hwnd, const std::vector<std::string>& _open_session_files, std::shared_ptr<NewSessionConfig> _new_session_config, bool _hosted);

bool gui_style(HWND _hwnd);

void gui_main(HWND _hwnd, bool& _animating);

void gui_destroy(HWND _hwnd);

void gui_log(LogLevel _level, const std::string& _text);

void gui_forSessions(std::function<bool(std::shared_ptr<Session>)> _callback);

bool gui_quitting(HWND _hwnd);

bool gui_session_open(HWND _hwnd, const std::string& _session_file);

// helpers for hosted

void gui_hosted_theme(const std::map<std::string, uint32_t>& _colors);

void gui_show_new_session(std::shared_ptr<NewSessionConfig> _new_session_config);

void gui_show_settings(void);

void gui_show_open(HWND _hwnd);

void gui_show_save(HWND _hwnd);

void gui_show_saveas(HWND _hwnd);

void gui_show_help(void);

void gui_show_about(void);

#ifdef WONDERLEAK_GUI_TEST
void gui_test_input();
bool gui_test_complete();
bool gui_test_buffer_size(unsigned int width, unsigned int height);
#endif
