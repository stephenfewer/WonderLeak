#pragma once

namespace ProcessSecurity
{
	typedef struct _Settings
	{
		bool fonts;
		bool system_call;
		bool child_process;
		bool dynamic_code;

		_Settings(void)
		{
			this->fonts = true;
			this->system_call = true;
			this->child_process = true;
			this->dynamic_code = true;
		}

	} Settings;

	void harden(const ProcessSecurity::Settings& _settings);
}