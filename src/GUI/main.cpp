#include "../Common/pch.h"

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "implot.h"
#include <d3d11.h>
#include <tchar.h>
// application
#include "../Common/ProcessSecurity.h"
#include "../Core/Settings.h"
#include "gui.h"
#include "hosted.h"
#include "NewSessionConfig.h"

#pragma comment(lib, "d3d11.lib")

#pragma comment(lib, "WonderLeakCore.lib")

// Data
static ID3D11Device* g_pd3dDevice = NULL;
static ID3D11DeviceContext* g_pd3dDeviceContext = NULL;
static IDXGISwapChain* g_pSwapChain = NULL;
static ID3D11RenderTargetView* g_mainRenderTargetView = NULL;

static bool g_hosted = false;

// Forward declarations of helper functions

bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

#ifdef WONDERLEAK_GUI_TEST
#include <crtdbg.h>

bool gui_test_buffer_size(unsigned int width, unsigned int height)
{
	DXGI_SWAP_CHAIN_DESC desc{};
	return SUCCEEDED(g_pSwapChain->GetDesc(&desc)) &&
		desc.BufferDesc.Width == width && desc.BufferDesc.Height == height;
}
#endif

int WINAPI wWinMain(
	_In_ HINSTANCE hInstance,
	_In_opt_ HINSTANCE hPrevInstance,
	_In_ LPWSTR lpCmdLine,
	_In_ int nShowCmd
)
{
#ifdef _DEBUG
	SetThreadDescription(GetCurrentThread(), L"GUI Main Thread");
#endif

	// Fail unattended runs instead of putting an assertion dialog behind the host.
#ifdef WONDERLEAK_GUI_TEST
	_set_error_mode(_OUT_TO_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#ifdef _DEBUG
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
#endif
#endif

	// Harden the process....
	ProcessSecurity::Settings security_settings;

	security_settings.child_process = false; // we spawn target processes to profile.
	security_settings.fonts = false; // we allow user to set custom fonts for the UI.
	security_settings.system_call = false; // we need GDI for the UI.
	security_settings.dynamic_code = false; // DirectX WARP needs to JIT code, but DirectX Hardware support does not. We disable ACG for all cases.

	ProcessSecurity::harden(security_settings);

	// Handle the command line options...
	std::vector<std::string> open_session_files;

	std::shared_ptr<NewSessionConfig> new_session_config;

	int argc = 0;
	std::unique_ptr<LPWSTR[], decltype(&LocalFree)> argv(CommandLineToArgvW(GetCommandLineW(), &argc), &LocalFree);
	std::string settings_file;
	std::string pipe_name;
	bool startup_smoke = false;
#ifdef WONDERLEAK_GUI_TEST
	bool test_settings = false;
#endif

	if (argv != nullptr)
	{
		std::string target_application;
		std::string command_line;
		std::string working_directory;
		std::string enviroment_variables;

		for (int idx = 1; idx < argc; idx++)
		{
			if (wcscmp(argv[idx], L"--settings") == 0 && idx + 1 < argc)
			{
				auto file = Util::wstring2string(argv[++idx]);
				if (Util::isValidFile(file) && Util::resolveFilePath(file)) {
					settings_file = std::move(file);
#ifdef WONDERLEAK_GUI_TEST
					test_settings = true;
#endif
				}
			}
			else if ((wcscmp(argv[idx], L"--host") == 0) && ((idx + 1) < argc))
			{
				auto host = Util::wstring2string(argv[++idx]);
				auto name = Util::string_format("settings.%s.json", host.c_str());
				if (host.empty() || !Util::getSpecialDirectory(Util::SpecialDirectories::sdApplicationLocal, settings_file, APPLICATION_TITLE, name.c_str(), true)) {
					return EXITCODE_FAILURE;
				}
				g_hosted = true;
#ifdef WONDERLEAK_GUI_TEST
				test_settings = false; // --host selects the VS settings until overridden.
#endif
			}
			else if (wcscmp(argv[idx], L"--startup-smoke") == 0)
			{
				startup_smoke = true;
			}
			else if ((wcscmp(argv[idx], L"--pipe") == 0) && ((idx + 1) < argc))
			{
				pipe_name = Util::wstring2string(argv[++idx]);
			}
			else if (((wcscmp(argv[idx], L"--session") == 0) || (wcscmp(argv[idx], L"-S") == 0)) && ((idx + 1) < argc))
			{
				auto file = Util::wstring2string(argv[++idx]);

				if (!Util::isValidFile(file)) {
					return EXITCODE_FAILURE;
				}

				open_session_files.emplace_back(file);
			}
			else if (((wcscmp(argv[idx], L"--current-dir") == 0) || (wcscmp(argv[idx], L"-D") == 0)) && (idx + 1 < argc))
			{
				working_directory = Util::wstring2string(argv[++idx]);

				if (!Util::isValidDirectory(working_directory)) {
					return EXITCODE_FAILURE;
				}
			}
			else if (((wcscmp(argv[idx], L"--environment") == 0) || (wcscmp(argv[idx], L"-E") == 0)) && (idx + 1 < argc))
			{
				if (!enviroment_variables.empty() && enviroment_variables.back() != ENVIROMENT_VARIABLE_DELIMINATOR) {
					enviroment_variables += ENVIROMENT_VARIABLE_DELIMINATOR;
				}
				enviroment_variables += Util::wstring2string(argv[++idx]);
			}
			else if ((wcscmp(argv[idx], L"--") == 0) && (idx + 1 < argc))
			{
				target_application = Util::wstring2string(argv[++idx]);

				if (!Util::resolveFilePath(target_application)) {
					return EXITCODE_FAILURE;
				}

				if (!Util::isValidFile(target_application)) {
					return EXITCODE_FAILURE;
				}

				for (auto i = idx + 1; i < argc; i++) {
					command_line += Util::quoteArgument(Util::wstring2string(argv[i])) + " ";
				}

				// stop processing arguments.
				break;
			}

		}

#ifdef WONDERLEAK_GUI_TEST
		if (!test_settings) {
			return EXITCODE_FAILURE;
		}
#endif
		// NewSessionConfig reads preferences in its constructor.
		Settings::get(settings_file);

		if (!target_application.empty())
		{
			new_session_config = std::make_shared<NewSessionConfig>();

			new_session_config->target_application = std::move(target_application);

			new_session_config->command_line = std::move(command_line);

			new_session_config->working_directory = std::move(working_directory);

			new_session_config->enviroment_variables = std::move(enviroment_variables);

			new_session_config->validate();
		}

	} // if (argv != nullptr)

#ifdef WONDERLEAK_GUI_TEST
	// Never drive a saved target or write test history to the user's settings.
	if (!startup_smoke || !test_settings || (!g_hosted && open_session_files.empty() &&
		(!new_session_config || new_session_config->command_line.find("/gui_wait") == std::string::npos))) {
		return EXITCODE_FAILURE;
	}
#endif

	// Create application window
	//ImGui_ImplWin32_EnableDpiAwareness();
	WNDCLASSEX wc = {
		sizeof(WNDCLASSEX),
		CS_CLASSDC,
		WndProc,
		0L,
		0L,
		GetModuleHandle(NULL),
		LoadIconW(GetModuleHandle(NULL), L"MAINICON"),
		NULL,
		NULL,
		NULL,
		_T(APPLICATION_TITLE),
		NULL
	};

	RegisterClassExW(&wc);

	auto hwnd = CreateWindowW(
		wc.lpszClassName,
		_T(APPLICATION_TITLE " " APPLICATION_VERSION_STRING),
		WS_OVERLAPPEDWINDOW,
		100,
		100,
		1280,
		800,
		NULL,
		NULL,
		wc.hInstance,
		nullptr
	);

	if (hwnd == NULL)
	{
		UnregisterClassW(wc.lpszClassName, wc.hInstance);

		return EXITCODE_FAILURE;
	}

	// Initialize Direct3D
	if (!CreateDeviceD3D(hwnd))
	{
		CleanupDeviceD3D();

		DestroyWindow(hwnd);

		UnregisterClassW(wc.lpszClassName, wc.hInstance);

		MessageBoxW(NULL, L"Failed to create the required DirectX 11 device.", _T(APPLICATION_TITLE), MB_OK | MB_ICONERROR);

		return EXITCODE_FAILURE;
	}

	// We want to accept drag and drop on the window and receive WM_DROPFILES messages.
	if (!g_hosted) {
		DragAcceptFiles(hwnd, TRUE);
	}

	// Show the window
	ShowWindow(
		hwnd,
		startup_smoke ?
			SW_HIDE :
			(Settings::get().getUIStartMaximized() ?
				SW_SHOWMAXIMIZED :
				SW_SHOWDEFAULT)
	);

	UpdateWindow(hwnd);

	if (g_hosted && !pipe_name.empty())
	{
		if (!hosted_init(GetCurrentThreadId(), pipe_name))
		{
			CleanupDeviceD3D();
			
			DestroyWindow(hwnd);

			UnregisterClassW(wc.lpszClassName, wc.hInstance);

			MessageBoxW(NULL, L"Failed to initialize the hosted environment.", _T(APPLICATION_TITLE), MB_OK | MB_ICONERROR);

			return EXITCODE_FAILURE;
		}
	}

	// Setup Dear ImGui context
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImPlot::CreateContext();

	ImGuiIO& io = ImGui::GetIO();

	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
	// Hidden smoke tests must not create visible secondary windows.
	if (!startup_smoke) {
		io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
	}

	io.ConfigViewportsNoTaskBarIcon = true;

	// We we drop the framerate to 0 where possible, we cannot blink the text inputs cursor, so
	// it only blinks when user move the mouse which is odd. We simply disable cursor blinking to 
	// avoid this and the cursor will always display in the selected text input.
	io.ConfigInputTextCursorBlink = false;

	// NewFrame will call ImGui::UpdateSettings and load settings from an ini file if this is set.
	io.IniFilename = nullptr;

	gui_init(hwnd, open_session_files, new_session_config, g_hosted);

	// Setup Platform/Renderer backends
	ImGui_ImplWin32_Init(hwnd);
	ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

	unsigned int smoke_frames = 0;
	bool smoke_failed = false;

	auto clear_color = ImVec4(0.45f, 0.55f, 0.60f, 1.00f);

	// Main loop
	MSG msg = { 0 };

	bool animating = false;

	while (msg.message != WM_QUIT)
	{
		// Poll and handle messages (inputs, window resize, etc.)
		// You can read the io.WantCaptureMouse, io.WantCaptureKeyboard flags to tell if dear imgui wants to use your inputs.
		// - When io.WantCaptureMouse is true, do not dispatch mouse input data to your main application.
		// - When io.WantCaptureKeyboard is true, do not dispatch keyboard input data to your main application.
		// Generally you may always pass all inputs to dear imgui, and hide them from your application based on those two flags.
		// Note: We pass NULL, as we are using ImGui viewports and we will end up with multiple windows so must process all of their handles.
		if (PeekMessageW(&msg, NULL, 0U, 0U, PM_REMOVE) != FALSE)
		{
			TranslateMessage(&msg);

			DispatchMessageW(&msg);

			continue;
		}

		if (g_hosted) {
			hosted_poll();
		}
		if (gui_style(hwnd))
		{
			ImGui_ImplDX11_InvalidateDeviceObjects();

			CleanupRenderTarget();

			CreateRenderTarget();

			ImGui_ImplDX11_CreateDeviceObjects();
		}

		// A resize or device reset can fail to recreate the back buffer.
		if (!g_mainRenderTargetView)
		{
			smoke_failed = true;
			break;
		}

		// Start the Dear ImGui frame

		ImGui_ImplDX11_NewFrame();

		ImGui_ImplWin32_NewFrame();

#ifdef WONDERLEAK_GUI_TEST
		gui_test_input();
#endif
		ImGui::NewFrame();

		gui_main(hwnd, animating);

		// Rendering
		
		ImGui::Render();

		const float clear_color_with_alpha[4] = { clear_color.x * clear_color.w, clear_color.y * clear_color.w, clear_color.z * clear_color.w, clear_color.w };
		
		g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);

		g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color_with_alpha);
		
		ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

		// Update and Render additional Platform Windows
		if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
		{
			ImGui::UpdatePlatformWindows();

			ImGui::RenderPlatformWindowsDefault();
		}

		const auto result = g_pSwapChain->Present(1, 0);
		if (startup_smoke)
		{
			// Give docking, fonts and the renderer time to initialize and draw.
			const auto* draw = ImGui::GetDrawData();
			if (FAILED(result) || !draw || !draw->Valid || draw->TotalVtxCount == 0) {
				smoke_failed = true;
				break;
			}
			++smoke_frames;
#ifdef WONDERLEAK_GUI_TEST
			// Hosted shutdown is driven by the extension disconnecting its pipes.
			if (!g_hosted && gui_test_complete()) {
				PostQuitMessage(0);
			}
			Sleep(4);
#else
			if (smoke_frames >= 6) {
				PostMessageW(hwnd, WM_CLOSE, 0, 0);
			}
#endif
			continue;
		}

		// If we are hosted, we do the render loop at 60fps to so when a command arrives
		// to display a window (new session/settings/about) or we gen a new session, we
		// display it as expected.
		if (!g_hosted && !animating)
		{
			MsgWaitForMultipleObjectsEx(
				0,
				nullptr,
				INFINITE,
				QS_ALLINPUT,
				MWMO_INPUTAVAILABLE | MWMO_ALERTABLE
			);
		}
	}

	// Cleanup...

#ifdef WONDERLEAK_GUI_TEST
	if (!gui_test_complete()) {
		smoke_failed = true;
	}
#endif
	gui_destroy(hwnd);

	// Profiling workers may log through the shared pipe until joined.
	hosted_cleanup();

	ImGui_ImplDX11_Shutdown();

	ImGui_ImplWin32_Shutdown();

	ImPlot::DestroyContext();

	ImGui::DestroyContext();

	CleanupDeviceD3D();

	DestroyWindow(hwnd);

	UnregisterClass(wc.lpszClassName, wc.hInstance);

	return (smoke_failed || (startup_smoke && smoke_frames < 6)) ? EXITCODE_FAILURE : EXITCODE_SUCCESS;
}

// Helper functions

bool CreateDeviceD3D(HWND hWnd)
{
	DXGI_SWAP_CHAIN_DESC sd = { 0 };

	sd.BufferCount = 2;
	sd.BufferDesc.Width = 0;
	sd.BufferDesc.Height = 0;
	sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	sd.BufferDesc.RefreshRate.Numerator = 60;
	sd.BufferDesc.RefreshRate.Denominator = 1;
	sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
	sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	sd.OutputWindow = hWnd;
	sd.SampleDesc.Count = 1;
	sd.SampleDesc.Quality = 0;
	sd.Windowed = TRUE;
	sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

	UINT createDeviceFlags = 0;

	D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;

	const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, };

	if (D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, NULL, createDeviceFlags, featureLevelArray, ARRAYSIZE(featureLevelArray), D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext) != S_OK)
	{
		// SF: Window7 (Tested on HyperV) may require this to run as expected.
		// Windows Sandbox will use the native GPU if the drivers are WDDM 2.5 or greater (use dxdiag.exe to check) and fall back to WARP if required.
		// Note: WARP relies on JIT to make it usable, so we must allow dynamic code (ACG) for that to happen, or else WARP uses an interpreter and it is painfully slow.
		if (D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, NULL, createDeviceFlags, featureLevelArray, ARRAYSIZE(featureLevelArray), D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext) != S_OK) {
			return false;
		}
	}

	CreateRenderTarget();

	return g_mainRenderTargetView != nullptr;
}

void CleanupDeviceD3D()
{
	CleanupRenderTarget();

	if (g_pSwapChain != nullptr)
	{
		g_pSwapChain->Release();

		g_pSwapChain = nullptr;
	}

	if (g_pd3dDeviceContext != nullptr)
	{
		g_pd3dDeviceContext->Release();

		g_pd3dDeviceContext = nullptr;
	}

	if (g_pd3dDevice != nullptr)
	{
		g_pd3dDevice->Release();

		g_pd3dDevice = nullptr;
	}
}

void CreateRenderTarget()
{
	ID3D11Texture2D* pBackBuffer = nullptr;

	g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));

	if (pBackBuffer != nullptr)
	{
		g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);

		pBackBuffer->Release();
	}
}

void CleanupRenderTarget()
{
	if (g_mainRenderTargetView != nullptr)
	{
		// ResizeBuffers also requires releasing the context's reference.
		g_pd3dDeviceContext->OMSetRenderTargets(0, nullptr, nullptr);
		g_mainRenderTargetView->Release();

		g_mainRenderTargetView = nullptr;
	}
}

// Forward declare message handler from imgui_impl_win32.cpp
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// Win32 message handler
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) {
		return true;
	}

	switch (msg)
	{
	case WM_SIZE:
		if (g_pd3dDevice != nullptr && wParam != SIZE_MINIMIZED)
		{
			CleanupRenderTarget();
			g_pSwapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
			CreateRenderTarget();
		}
		return 0;
	case WM_SYSCOMMAND:
		if ((wParam & 0xfff0) == SC_KEYMENU) { // Disable ALT application menu
			return 0;
		}
		break;
	case WM_DROPFILES:
	{
		// no drop file support if we are hosted in something else.
		if (g_hosted) {
			break;
		}

		auto max = DragQueryFileW((HDROP)wParam, 0xFFFFFFFF, nullptr, 0u);

		if (max != 0xFFFFFFFF)
		{
			for (UINT i = 0; i < max; i++)
			{
				// Note: return value does not include the null terminator.
				auto sz = DragQueryFileW((HDROP)wParam, i, nullptr, 0u);

				if (sz == 0xFFFFFFFF) {
					continue;
				}

				auto buffer = std::make_unique<wchar_t[]>(sz + 1);

				if (DragQueryFileW((HDROP)wParam, i, buffer.get(), sz + 1) != sz) {
					continue;
				}

				gui_session_open(hWnd, Util::wstring2string(std::wstring(buffer.get(), sz)));
			}
		}

		DragFinish((HDROP)wParam);
		break;
	}
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	case WM_CLOSE:
		// The Visual Studio host also uses this result to honor cancellation.
		if (!gui_quitting(hWnd)) {
			return 1;
		}
		PostQuitMessage(0);
		return 0;
	default:
		break;
	}
	return DefWindowProcW(hWnd, msg, wParam, lParam);
}
