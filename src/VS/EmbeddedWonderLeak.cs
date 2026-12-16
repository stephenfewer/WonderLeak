using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Pipes;
using System.Runtime.InteropServices;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Text;
using Microsoft.VisualStudio.PlatformUI;
using Microsoft.VisualStudio.Shell;
using Microsoft.VisualStudio.Shell.Interop;
using Microsoft.VisualStudio.Threading;
using Microsoft.Win32;

// Note: Newtonsoft.Json is shipped with VS since vs2015 (14.0).
// https://devblogs.microsoft.com/visualstudio/using-newtonsoft-json-in-a-visual-studio-extension/
using Newtonsoft.Json.Linq;

namespace WonderLeakVS
{
    class WinAPI
    {
        [DllImport("user32.dll")]
        public static extern bool SetForegroundWindow(IntPtr hWnd);
    }

    public sealed class EmbeddedWonderLeak
    {
        private static readonly EmbeddedWonderLeak instance = new EmbeddedWonderLeak();

        static EmbeddedWonderLeak() { }

        private EmbeddedWonderLeak()
        {
            VSColorTheme.ThemeChanged += this.OnThemeChanged;
        }

        public static EmbeddedWonderLeak Instance
        {
            get
            {
                return instance;
            }
        }

        public static readonly string Title = "WonderLeak";

        public static readonly string Company = "WonderLeak";

        public static readonly string ComponentGUI = "WonderLeakGUI.exe";

        private const int MaximumHostedMessageSize = 16 * 1024 * 1024;

        Process wonderleakgui_proccess = null;
        private IntPtr embeddedHandle;

        NamedPipeServerStream wonderleakgui_pipe_in = null;
        NamedPipeServerStream wonderleakgui_pipe_out = null;

        IVsOutputWindowPane wonderleakOutputPane = null;

        public AsyncPackage package = null;

        private void ReleaseGUI()
        {
            this.embeddedHandle = IntPtr.Zero;
            this.wonderleakgui_pipe_in?.Dispose();
            this.wonderleakgui_pipe_in = null;
            this.wonderleakgui_pipe_out?.Dispose();
            this.wonderleakgui_pipe_out = null;

            var process = this.wonderleakgui_proccess;
            this.wonderleakgui_proccess = null;
            if (process == null)
            {
                return;
            }
            try
            {
                if (!process.HasExited)
                {
                    process.Kill();
                }
            }
            catch (Exception ex) when (ex is InvalidOperationException || ex is System.ComponentModel.Win32Exception)
            {
                Debug.WriteLine($"WonderLeakVS: GUI cleanup: {ex.Message}");
            }
            finally
            {
                process.Dispose();
            }
        }

        public void Cleanup()
        {
            VSColorTheme.ThemeChanged -= this.OnThemeChanged;
            this.ReleaseGUI();
            this.package = null;
            this.wonderleakOutputPane = null;
        }

        public bool OnClose()
        {
            var process = this.wonderleakgui_proccess;
            if (process != null && !process.HasExited)
            {
                // Disconnecting either pipe can terminate the GUI before it can
                // ask about unsaved sessions. Keep both open until it has exited.
                this.SetForegroundWindow();
                if (!EmbeddedWindow.RequestClose(this.embeddedHandle) && !process.HasExited)
                {
                    return false;
                }
                if (!process.WaitForExit(30000))
                {
                    return false;
                }
            }
            this.ReleaseGUI();
            return true;
        }

        public bool SpawnGUI(WonderLeakWindow _window = null)
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            if (this.wonderleakgui_proccess != null && !this.wonderleakgui_proccess.HasExited)
            {
                return this.embeddedHandle != IntPtr.Zero;
            }

            this.ReleaseGUI();
            try
            {
                // get GUI path early so we can fail before we create pipes.
                var gui_path = this.GetComponentPath(EmbeddedWonderLeak.ComponentGUI);

                if (gui_path == null)
                {
                    VsShellUtilities.ShowMessageBox(
                        this.package,
#if DEBUG
                        "Set WONDERLEAK_DEBUG_GUI_DIR to the build directory containing WonderLeakGUI.exe and restart Visual Studio.",
#else
                        "Install the WonderLeak desktop application for this Windows user before using the extension.",
#endif
                        EmbeddedWonderLeak.Title + " - Error",
                        OLEMSGICON.OLEMSGICON_CRITICAL,
                        OLEMSGBUTTON.OLEMSGBUTTON_OK,
                        OLEMSGDEFBUTTON.OLEMSGDEFBUTTON_FIRST
                    );

                    return false;
                }

                var pipe_name = Path.GetRandomFileName().Replace(".", "");
                var pipe_security = new PipeSecurity();
                using (var identity = WindowsIdentity.GetCurrent())
                {
                    if (identity.User == null)
                    {
                        return false;
                    }
                    pipe_security.AddAccessRule(
                        new PipeAccessRule(
                            identity.User,
                            PipeAccessRights.ReadWrite |
                                PipeAccessRights.CreateNewInstance,
                            AccessControlType.Allow
                        )
                    );
                }

                this.wonderleakgui_pipe_in = new NamedPipeServerStream(
                    EmbeddedWonderLeak.Title + "_" + pipe_name + "_in",
                    PipeDirection.In,
                    1,
                    PipeTransmissionMode.Byte,
                    PipeOptions.Asynchronous,
                    0,
                    0,
                    pipe_security
                );

                this.wonderleakgui_pipe_out = new NamedPipeServerStream(
                    EmbeddedWonderLeak.Title + "_" + pipe_name + "_out",
                    PipeDirection.Out,
                    1,
                    PipeTransmissionMode.Byte,
                    PipeOptions.Asynchronous,
                    0,
                    0,
                    pipe_security
                );

                var arguments = "--host " + GetVisualStudioHost() + " --pipe " + pipe_name;

                this.wonderleakgui_proccess = Process.Start(gui_path, arguments);
                if (this.wonderleakgui_proccess == null)
                {
                    throw new InvalidOperationException("Failed to spawn '" + gui_path + "'.");
                }

                this.embeddedHandle = ThreadHelper.JoinableTaskFactory.Run(() =>
                    EmbeddedWindow.WaitForWindowAsync(this.wonderleakgui_proccess,
                        this.wonderleakgui_pipe_in, this.wonderleakgui_pipe_out, TimeSpan.FromSeconds(30)));
                System.Threading.ThreadPool.QueueUserWorkItem(ReadMessages, this.wonderleakgui_pipe_in);

                if (_window == null)
                {
                    _window = this.package.FindToolWindow(typeof(WonderLeakWindow), 0, true) as WonderLeakWindow;
                }

                if (!(_window?.Content is WonderLeakWindowControl control))
                {
                    throw new InvalidOperationException("The WonderLeak tool window was not created.");
                }

                EmbeddedWindow.Attach(this.embeddedHandle, control.panel.Handle);
                this.ResizeGUI(control.panel.ClientSize.Width, control.panel.ClientSize.Height);
                return this.ThemeGUI();
            }
            catch (Exception ex)
            {
                this.ReleaseGUI();
                VsShellUtilities.ShowMessageBox(this.package, ex.Message, EmbeddedWonderLeak.Title + " - Error",
                    OLEMSGICON.OLEMSGICON_CRITICAL, OLEMSGBUTTON.OLEMSGBUTTON_OK, OLEMSGDEFBUTTON.OLEMSGDEFBUTTON_FIRST);
                return false;
            }
        }

        private bool ThemeGUI()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            Func<System.Drawing.Color, string> ColorToString = (System.Drawing.Color c) =>
            {
                return c.ToArgb().ToString(CultureInfo.InvariantCulture);
            };

            Func<System.Drawing.Color, float, string> ColorAlphaToString = (System.Drawing.Color c, float alpha) =>
            {
                return ColorToString(System.Drawing.Color.FromArgb(((byte)(255.0f * alpha)), c.R, c.G, c.B));
            };

            var colors = new StringBuilder(2048);

            colors.Append("\"ImGuiCol_Text\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ComboBoxItemTextBrushKey))).Append(", "); // textColor
            colors.Append("\"ImGuiCol_TextDisabled\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ComboBoxItemTextInactiveBrushKey))).Append(", "); // textDisabledColor
            colors.Append("\"ImGuiCol_WindowBg\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey))).Append(", "); // bgColor // Background of normal windows
            colors.Append("\"ImGuiCol_ChildBg\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey))).Append(", "); // bgColor // Background of child windows
            colors.Append("\"ImGuiCol_PopupBg\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey))).Append(", "); // bgColor // Background of popups, menus, tooltips windows
            colors.Append("\"ImGuiCol_Border\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowFloatingFrameBrushKey))).Append(", "); // borderColor
            colors.Append("\"ImGuiCol_BorderShadow\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowFloatingFrameBrushKey))).Append(", "); // borderColor
            colors.Append("\"ImGuiCol_FrameBg\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.ComboBoxBackgroundBrushKey))).Append(", "); // panelColor // Background of checkbox, radio button, plot, slider, text input
            colors.Append("\"ImGuiCol_FrameBgHovered\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.ComboBoxBackgroundHoverBrushKey))).Append(", "); // lightBgColor
            colors.Append("\"ImGuiCol_FrameBgActive\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.ComboBoxBackgroundPressedBrushKey))).Append(", "); // veryLightBgColor
            colors.Append("\"ImGuiCol_TitleBg\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey))).Append(", "); // bgColor
            colors.Append("\"ImGuiCol_TitleBgActive\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey))).Append(", "); // bgColor
            colors.Append("\"ImGuiCol_TitleBgCollapsed\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey))).Append(", "); // bgColor
            colors.Append("\"ImGuiCol_MenuBarBg\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.ComboBoxBackgroundBrushKey))).Append(", "); // panelColor
            colors.Append("\"ImGuiCol_ScrollbarBg\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ScrollBarBackgroundBrushKey))).Append(", "); // panelColor // ScrollBarBackgroundBrushKey
            colors.Append("\"ImGuiCol_ScrollbarGrab\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ScrollBarThumbBackgroundBrushKey))).Append(", "); // lightBgColor // ScrollBarThumbBackgroundBrushKey
            colors.Append("\"ImGuiCol_ScrollbarGrabHovered\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ScrollBarThumbMouseOverBackgroundBrushKey))).Append(", "); // veryLightBgColor // FileTabScrollBarThumbHoverBrushKey
            colors.Append("\"ImGuiCol_ScrollbarGrabActive\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ScrollBarThumbPressedBackgroundBrushKey))).Append(", "); // veryLightBgColor // FileTabScrollBarThumbPressedBrushKey         
            colors.Append("\"ImGuiCol_CheckMark\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.CheckBoxGlyphBrushKey))).Append(", "); // panelActiveColor
            colors.Append("\"ImGuiCol_SliderGrab\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ScrollBarThumbBackgroundBrushKey))).Append(", "); // panelHoverColor
            colors.Append("\"ImGuiCol_SliderGrabActive\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ScrollBarThumbPressedBackgroundBrushKey))).Append(", "); // panelActiveColor
            colors.Append("\"ImGuiCol_Button\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.ButtonDefaultBrushKey))).Append(", "); // panelColor // MainWindowButtonActiveBorderBrushKey
            colors.Append("\"ImGuiCol_ButtonHovered\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.ButtonHoverBrushKey))).Append(", "); // panelHoverColor // MainWindowButtonHoverActiveBrushKey
            colors.Append("\"ImGuiCol_ButtonActive\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.ButtonPressedBrushKey))).Append(", "); // panelHoverColor // MainWindowButtonDownBrushKey (blue)
            colors.Append("\"ImGuiCol_Header\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(TreeViewColors.SelectedItemInactiveBrushKey))).Append(", "); // panelActiveColor // Header* colors are used for CollapsingHeader, TreeNode, Selectable, MenuItem
            colors.Append("\"ImGuiCol_HeaderHovered\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(TreeViewColors.SelectedItemActiveBrushKey))).Append(", "); // panelHoverColor
            colors.Append("\"ImGuiCol_HeaderActive\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(TreeViewColors.SelectedItemActiveBrushKey))).Append(", "); // panelActiveColor
            colors.Append("\"ImGuiCol_Separator\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.CommandBarMenuSeparatorBrushKey))).Append(", "); // borderColor
            colors.Append("\"ImGuiCol_SeparatorHovered\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.CommandBarMenuMouseOverSeparatorBrushKey))).Append(", "); // panelActiveColor, 0.2f
            colors.Append("\"ImGuiCol_SeparatorActive\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.CommandBarMenuMouseOverSeparatorBrushKey))).Append(", "); // panelActiveColor
            colors.Append("\"ImGuiCol_ResizeGrip\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.ButtonDefaultBrushKey))).Append(", "); // bgColor
            colors.Append("\"ImGuiCol_ResizeGripHovered\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.ButtonHoverBrushKey))).Append(", "); // panelActiveColor, 0.2f
            colors.Append("\"ImGuiCol_ResizeGripActive\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.ButtonPressedBrushKey))).Append(", "); // panelActiveColor
            colors.Append("\"ImGuiCol_Tab\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey))).Append(", "); // bgColor
            colors.Append("\"ImGuiCol_TabHovered\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.FileTabHotGradientTopBrushKey))).Append(", "); // panelHoverColor
            colors.Append("\"ImGuiCol_TabActive\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.FileTabSelectedGradientTopBrushKey))).Append(", "); // panelActiveColor
            colors.Append("\"ImGuiCol_TabUnfocused\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.FileTabInactiveGradientTopBrushKey))).Append(", "); // bgColor
            colors.Append("\"ImGuiCol_TabUnfocusedActive\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.FileTabHotGradientTopBrushKey))).Append(", "); // panelActiveColor
            colors.Append("\"ImGuiCol_DockingPreview\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(TreeViewColors.SelectedItemActiveBrushKey))).Append(", "); // panelActiveColor // Preview overlay color when about to docking something
            colors.Append("\"ImGuiCol_DockingEmptyBg\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.EnvironmentBackgroundBrushKey))).Append(", "); // bgColor // Background color for empty node (e.g. CentralNode with no window docked into it)
            colors.Append("\"ImGuiCol_PlotLines\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(TreeViewColors.SelectedItemInactiveBrushKey))).Append(", "); // panelActiveColor
            colors.Append("\"ImGuiCol_PlotLinesHovered\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(TreeViewColors.SelectedItemActiveBrushKey))).Append(", "); // panelHoverColor
            colors.Append("\"ImGuiCol_PlotHistogram\" : ").Append(ColorToString(System.Drawing.Color.FromArgb(255, 0, 127, 70))).Append(", "); // This is the same green as BEGIN_IMGUI_BUTTONCOLOR_GREEN
            colors.Append("\"ImGuiCol_PlotHistogramHovered\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(TreeViewColors.SelectedItemActiveBrushKey))).Append(", "); // panelHoverColor
            colors.Append("\"ImGuiCol_TableHeaderBg\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(HeaderColors.DefaultBrushKey))).Append(", "); // panelColor // Table header background
            colors.Append("\"ImGuiCol_TableBorderStrong\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(HeaderColors.SeparatorLineBrushKey))).Append(", "); // bgColor // Table outer and header borders (prefer using Alpha=1.0 here)
            colors.Append("\"ImGuiCol_TableBorderLight\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(HeaderColors.SeparatorLineBrushKey))).Append(", "); // bgColor // Table inner borders (prefer using Alpha=1.0 here)
            colors.Append("\"ImGuiCol_TableRowBg\" : ").Append(ColorToString(System.Drawing.Color.Transparent)).Append(", "); // panelColor, 0.4f // Table row background (even rows)
            colors.Append("\"ImGuiCol_TableRowBgAlt\" : ").Append(ColorToString(System.Drawing.Color.Transparent)).Append(", "); // panelColor, 0.8f // Table row background (odd rows)
            colors.Append("\"ImGuiCol_TextSelectedBg\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(CommonControlsColors.CheckBoxBackgroundPressedColorKey))).Append(", "); // panelActiveColor
            colors.Append("\"ImGuiCol_DragDropTarget\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey))).Append(", "); // bgColor
            colors.Append("\"ImGuiCol_NavHighlight\" : ").Append(ColorToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey))).Append(", "); // bgColor // Gamepad/keyboard: current highlighted item
            colors.Append("\"ImGuiCol_NavWindowingHighlight\" : ").Append(ColorAlphaToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey), 0.25f)).Append(", "); // lightBgColor // Highlight window when using CTRL+TAB
            colors.Append("\"ImGuiCol_NavWindowingDimBg\" : ").Append(ColorAlphaToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey), 0.25f)).Append(", "); // textDisabledColor, 0.2f // Darken/colorize entire screen behind the CTRL+TAB window list, when active
            colors.Append("\"ImGuiCol_ModalWindowDimBg\" : ").Append(ColorAlphaToString(VSColorTheme.GetThemedColor(EnvironmentColors.ToolWindowBackgroundBrushKey), 0.25f)); // textDisabledColor, 0.35f  Darken/colorize entire screen behind a modal window, when one is active

            return this.SendJSON(
                "{ \"Command\" : \"Theme\", \"Theme\" : { \"Colors\" : { " + colors.ToString() + " } } }", false
                );
        }

        private void OnThemeChanged(ThemeChangedEventArgs e)
        {
            ThreadHelper.JoinableTaskFactory.Run(async () =>
            {
                await ThreadHelper.JoinableTaskFactory.SwitchToMainThreadAsync();
                if (this.embeddedHandle != IntPtr.Zero && !this.wonderleakgui_proccess.HasExited)
                {
                    this.ThemeGUI();
                }
            });
        }

        private void SetForegroundWindow()
        {
            if (this.wonderleakgui_proccess != null)
            {
                if (!this.wonderleakgui_proccess.HasExited)
                {
                    WinAPI.SetForegroundWindow(this.embeddedHandle);
                }
            }
        }

        private bool SendJSON(string json, bool activate = true)
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            if (activate && !this.SpawnGUI())
            {
                return false;
            }

            if (this.wonderleakgui_pipe_out == null || !this.wonderleakgui_pipe_out.IsConnected || json.Length == 0)
            {
                VsShellUtilities.ShowMessageBox(
                    this.package,
                    "The pipe out is broken.",
                    EmbeddedWonderLeak.Title + " - Error",
                    OLEMSGICON.OLEMSGICON_CRITICAL,
                    OLEMSGBUTTON.OLEMSGBUTTON_OK,
                    OLEMSGDEFBUTTON.OLEMSGDEFBUTTON_FIRST
                );

                return false;
            }

            try
            {
                if (activate)
                {
                    this.SetForegroundWindow();
                }

                var data_buffer = Encoding.UTF8.GetBytes(json);
                if (data_buffer.Length > MaximumHostedMessageSize)
                {
                    return false;
                }
                
                Int32 length = data_buffer.Length;  // Use byte length, not character count
                
                var length_buffer = BitConverter.GetBytes(length);

                this.wonderleakgui_pipe_out.Write(length_buffer, 0, length_buffer.Length);
                
                this.wonderleakgui_pipe_out.Write(data_buffer, 0, data_buffer.Length);
            }
            catch (Exception e)
            {
                VsShellUtilities.ShowMessageBox(
                    this.package,
                    "Exception when sending command: " + e.Message,
                    EmbeddedWonderLeak.Title + " - Error",
                    OLEMSGICON.OLEMSGICON_CRITICAL,
                    OLEMSGBUTTON.OLEMSGBUTTON_OK,
                    OLEMSGDEFBUTTON.OLEMSGDEFBUTTON_FIRST
                );

                return false;
            }

            return true;
        }
        private static int ReadFully(Stream stream, byte[] buffer, int offset, int count)
        {
            int totalRead = 0;
            while (totalRead < count)
            {
                int bytesRead = stream.Read(buffer, offset + totalRead, count - totalRead);
                if (bytesRead == 0)
                    return totalRead; // End of stream
                totalRead += bytesRead;
            }
            return totalRead;
        }

        static void ReadMessages(object state)
        {
            try
            {
                var pipe = (NamedPipeServerStream)state;

                while (true)
                {
                    var length_buffer = new byte[sizeof(Int32)];

                    if (ReadFully(pipe, length_buffer, 0, sizeof(Int32)) != sizeof(Int32))
                    {
                        break;
                    }

                    var data_length = BitConverter.ToInt32(length_buffer, 0);
                    if (data_length <= 0 || data_length > MaximumHostedMessageSize)
                    {
                        break;
                    }

                    var data_buffer = new byte[data_length];

                    if (ReadFully(pipe, data_buffer, 0, data_length) != data_length)
                    {
                        break;
                    }

                    var json_message = Encoding.UTF8.GetString(data_buffer, 0, data_length);

                    JObject root = JObject.Parse(json_message);
                    if (root != null)
                    {
                        switch (((string)root["Command"]))
                        {
                            case "Open":
                                {
                                    var openObj = root["Open"];

                                    if (openObj == null)
                                    { 
                                        break;
                                    }

                                    var pathToken = openObj["Path"];
                                    var lineToken = openObj["Line"];

                                    if (pathToken == null || lineToken == null)
                                    {
                                        break;
                                    }

                                    string path = pathToken.Value<string>();
                                    // The GUI sends a uint32_t. An out-of-range line
                                    // must not stop the reader for all future messages.
                                    if (lineToken.Type != JTokenType.Integer ||
                                        !int.TryParse(lineToken.ToString(), NumberStyles.None, CultureInfo.InvariantCulture, out int line) ||
                                        line == 0 || !File.Exists(path))
                                    {
                                        break;
                                    }

                                    ThreadHelper.JoinableTaskFactory.Run(async () =>
                                    {
                                        await ThreadHelper.JoinableTaskFactory.SwitchToMainThreadAsync();

                                        try
                                        {
                                            var dte = Package.GetGlobalService(typeof(EnvDTE.DTE)) as EnvDTE.DTE;

                                            if (dte != null)
                                            {
                                                var file_window = dte.ItemOperations.OpenFile(path, EnvDTE.Constants.vsViewKindTextView);

                                                if (file_window != null)
                                                {
                                                    var file_selection = file_window.Document.Selection as EnvDTE.TextSelection;

                                                    file_selection.GotoLine(line, true);
                                                }
                                            }
                                        }
                                        catch
                                        {
                                            return;
                                        }
                                    });

                                    break;
                                }
                            case "Log":
                                {
                                    var logObj = root["Log"];

                                    if (logObj == null)
                                    { 
                                        break;
                                    }

                                    var textToken = logObj["Text"];

                                    if (textToken == null) 
                                    { 
                                        break;
                                    }

                                    var text = textToken.Value<string>();

                                    ThreadHelper.JoinableTaskFactory.Run(async () =>
                                    {
                                        await ThreadHelper.JoinableTaskFactory.SwitchToMainThreadAsync();

                                        try
                                        {
                                            if (EmbeddedWonderLeak.Instance.wonderleakOutputPane == null)
                                            {
                                                var customGuid = new Guid("16F5FD34-DF0D-4879-B8E4-A475737BA43E");

                                                EmbeddedWonderLeak.Instance.wonderleakOutputPane = EmbeddedWonderLeak.Instance.package.GetOutputPane(
                                                    customGuid,
                                                    EmbeddedWonderLeak.Title
                                                );
                                            }

                                            if (EmbeddedWonderLeak.Instance.wonderleakOutputPane != null)
                                            {
                                                EmbeddedWonderLeak.Instance.wonderleakOutputPane.Activate();

                                                EmbeddedWonderLeak.Instance.wonderleakOutputPane.OutputStringThreadSafe(text);
                                            }
                                        }
                                        catch
                                        {
                                            return;
                                        }
                                    });

                                    break;
                                }
                            default:
                                {
                                    break;
                                }
                        } // switch (((string)root["Command"]))

                    } // if (root != null)
                } // while (true)
            }
            catch (ObjectDisposedException)
            {
                // Pipe was closed, exit silently.
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"WonderLeakVS: ReadMessages exception: {ex.Message}");
            }
        }

        public void ResizeGUI(int width, int height)
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            if (this.wonderleakgui_proccess != null)
            {
                if (!this.wonderleakgui_proccess.HasExited)
                {
                    EmbeddedWindow.Resize(this.embeddedHandle, width, height);
                }
            }
        }
        public bool NewSessionCustom(string target, string arguments, string directory, string environment)
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            return this.SendJSON(
                "{ \"Command\" : \"NewSessionCustom\", \"NewSessionCustom\" : { \"Target\" : " + this.EscapeJSON(target) +
                ", \"Arguments\" : " + this.EscapeJSON(arguments) +
                ", \"Directory\" : " + this.EscapeJSON(directory) +
                ", \"Environment\" : " + this.EscapeJSON(environment) + " } }"
                );
        }

        public bool NewSessionDefault()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            return this.SendJSON("{ \"Command\" : \"NewSessionDefault\" }");
        }

        public bool Settings()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            return this.SendJSON("{ \"Command\" : \"Settings\" }");
        }

        public bool Open()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            return this.SendJSON("{ \"Command\" : \"Open\" }");
        }

        public bool Save()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            return this.SendJSON("{ \"Command\" : \"Save\" }");
        }

        public bool SaveAs()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            return this.SendJSON("{ \"Command\" : \"SaveAs\" }");
        }

        public bool Help()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            return this.SendJSON("{ \"Command\" : \"Help\" }");
        }

        public bool About()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            return this.SendJSON("{ \"Command\" : \"About\" }");
        }

        private static string GetVisualStudioHost()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            string version = null;
            try
            {
                var dte = Package.GetGlobalService(typeof(EnvDTE.DTE)) as EnvDTE.DTE;
                version = dte?.Version;
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"WonderLeakVS: GetVisualStudioHost failed: {ex.Message}");
            }

            return EmbeddedWindow.GetHostName(version);
        }

        private string EscapeJSON(string value)
        {
            try
            {
                return Newtonsoft.Json.JsonConvert.ToString(value);
            }
            catch (ArgumentException)
            {
                return "";
            }
        }

        private string GetComponentPath(string component_file)
        {
#if DEBUG
            string app_path = Environment.GetEnvironmentVariable("WONDERLEAK_DEBUG_GUI_DIR");
            if (string.IsNullOrWhiteSpace(app_path) || !Path.IsPathRooted(app_path))
            {
                return null;
            }
#else
            string app_path = null;

            if (Environment.Is64BitOperatingSystem)
            {
                app_path = Registry.GetValue("HKEY_CURRENT_USER\\Software\\" + EmbeddedWonderLeak.Company + "\\" + EmbeddedWonderLeak.Title, "ApplicationPath64", null) as string;

                if (app_path == null)
                {
                    app_path = Registry.GetValue("HKEY_CURRENT_USER\\Software\\" + EmbeddedWonderLeak.Company + "\\" + EmbeddedWonderLeak.Title, "ApplicationPath", null) as string;
                }
            }
            else
            {
                app_path = Registry.GetValue("HKEY_CURRENT_USER\\Software\\" + EmbeddedWonderLeak.Company + "\\" + EmbeddedWonderLeak.Title, "ApplicationPath", null) as string;
            }
#endif
            if (app_path == null)
            {
                return null;
            }

            var gui_path = Path.Combine(app_path, component_file);

            if (!File.Exists(gui_path))
            {
                return null;
            }

            return gui_path;
        }
    }
}
