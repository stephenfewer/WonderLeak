using System;
using System.Diagnostics;
using System.IO.Pipes;
using System.Runtime.InteropServices;
using System.Threading.Tasks;

namespace WonderLeakVS
{
    // Shared with the unattended tool-window test. No Visual Studio services required.
    public static class EmbeddedWindow
    {
        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string name);

        [DllImport("user32.dll")]
        private static extern int GetWindowThreadProcessId(IntPtr handle, out int process);

        [DllImport("user32.dll")]
        private static extern IntPtr GetParent(IntPtr child);

        [DllImport("user32.dll")]
        private static extern IntPtr SendMessageTimeoutW(IntPtr window, uint message, IntPtr wParam,
            IntPtr lParam, uint flags, uint timeout, out IntPtr result);

        [DllImport("user32.dll")]
        private static extern IntPtr SetParent(IntPtr hWndChild, IntPtr hWndNewParent);

        [DllImport("user32.dll")]
        private static extern int SetWindowLong(IntPtr hWnd, int nIndex, int dwNewLong);

        [DllImport("user32.dll", SetLastError = true)]
        private static extern int GetWindowLong(IntPtr hWnd, int nIndex);

        [DllImport("user32.dll")]
        private static extern bool SetWindowPos(IntPtr hWnd, IntPtr hWndInsertAfter, int X, int Y, int cx, int cy, int uFlags);

        private const int GWL_STYLE = -16;
        private const int WS_CAPTION = 0x00C00000;
        private const int WS_THICKFRAME = 0x00040000;
        private const int WS_CHILD = 0x40000000;
        private const int WS_POPUP = unchecked((int)0x80000000);
        private const int SWP_NOZORDER = 0x0004;
        private const int SWP_NOACTIVATE = 0x0010;
        private const int SWP_FRAMECHANGED = 0x0020;
        private const uint WM_CLOSE = 0x0010;

        // The GUI uses --host to select settings.<host>.json.
        public static string GetHostName(string dteVersion)
        {
            if (Version.TryParse(dteVersion, out var version))
            {
                switch (version.Major)
                {
                    case 17: return "vs2022";
                    case 18: return "vs2026";
                }
            }
            return "vs";
        }

        // The GUI creates its window before opening both pipes. Input idle alone
        // does not guarantee that the host can send the initial theme and command.
        public static async Task<IntPtr> WaitForWindowAsync(Process process,
            NamedPipeServerStream incoming, NamedPipeServerStream outgoing, TimeSpan timeout)
        {
            var connected = Task.WhenAll(incoming.WaitForConnectionAsync(), outgoing.WaitForConnectionAsync());
            var elapsed = Stopwatch.StartNew();
            while (!connected.IsCompleted)
            {
                if (process.HasExited)
                {
                    throw new InvalidOperationException("The WonderLeak GUI exited before connecting.");
                }
                if (elapsed.Elapsed >= timeout)
                {
                    throw new TimeoutException("Timed out connecting to the WonderLeak GUI.");
                }
                await Task.WhenAny(connected, Task.Delay(100)).ConfigureAwait(false);
            }
            await connected.ConfigureAwait(false);

            var window = IntPtr.Zero;
            while ((window = FindWindowEx(IntPtr.Zero, window, "WonderLeak", null)) != IntPtr.Zero)
            {
                GetWindowThreadProcessId(window, out int owner);
                if (owner == process.Id)
                {
                    return window;
                }
            }
            throw new InvalidOperationException("The WonderLeak GUI window was not found.");
        }

        public static void Attach(IntPtr child, IntPtr panel)
        {
            int style = GetWindowLong(child, GWL_STYLE);
            style &= ~(WS_CAPTION | WS_THICKFRAME | WS_POPUP);
            SetWindowLong(child, GWL_STYLE, style | WS_CHILD);
            SetParent(child, panel);
            if (GetParent(child) != panel || (GetWindowLong(child, GWL_STYLE) & WS_CHILD) == 0)
            {
                throw new InvalidOperationException("Could not embed the WonderLeak GUI window.");
            }
        }

        public static void Resize(IntPtr child, int width, int height)
        {
            SetWindowPos(child, IntPtr.Zero, 0, 0, width, height,
                SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }

        public static bool RequestClose(IntPtr child)
        {
            // A nonzero reply means that the user cancelled the save prompt.
            return SendMessageTimeoutW(child, WM_CLOSE, IntPtr.Zero, IntPtr.Zero,
                0, 30000, out IntPtr reply) != IntPtr.Zero && reply == IntPtr.Zero;
        }
    }
}
