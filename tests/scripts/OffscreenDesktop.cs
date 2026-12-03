// Test support: runs a program on a desktop nobody sees, so the message boxes of a failure
// path can be read and closed without a window on the owner's screen. C# 5 for PowerShell 5.1.
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;

public static class OffscreenDesktop
{
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct StartupInfo
    {
        public int cb;
        public string reserved, desktop, title;
        public int x, y, xSize, ySize, xChars, yChars, fill, flags;
        public short showWindow, reserved2Size;
        public IntPtr reserved2, stdIn, stdOut, stdErr;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct ProcessInformation
    {
        public IntPtr process, thread;
        public int processId, threadId;
    }

    delegate bool WindowCallback(IntPtr window, IntPtr lParam);

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr CreateDesktopW(string name, IntPtr device, IntPtr mode, int flags, uint access, IntPtr attributes);
    [DllImport("user32.dll")] static extern bool CloseDesktop(IntPtr desktop);
    [DllImport("user32.dll")] static extern bool EnumDesktopWindows(IntPtr desktop, WindowCallback callback, IntPtr lParam);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr parent, WindowCallback callback, IntPtr lParam);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr window, StringBuilder text, int size);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool CreateProcessW(string application, StringBuilder commandLine, IntPtr processAttributes, IntPtr threadAttributes,
        bool inheritHandles, uint flags, IntPtr environment, string directory, ref StartupInfo startup, out ProcessInformation info);
    [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr handle, uint milliseconds);
    [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr process, out int code);
    [DllImport("kernel32.dll")] static extern bool TerminateProcess(IntPtr process, int code);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);

    public sealed class Result
    {
        public int ExitCode;
        public bool Killed;
        public List<string> Texts = new List<string>();
    }

    // Every 100 ms a window with controls (a dialog) has their text read and gets WM_CLOSE (an
    // MB_OK box then returns IDOK); a console has none and stays. Killed after timeoutMs.
    public static Result Run(string commandLine, long timeoutMs)
    {
        string name = "ssa-test-" + Guid.NewGuid().ToString("N");
        IntPtr desktop = CreateDesktopW(name, IntPtr.Zero, IntPtr.Zero, 0, 0x10000000u, IntPtr.Zero);
        if (desktop == IntPtr.Zero) throw new Win32Exception();
        var result = new Result();
        try
        {
            var startup = new StartupInfo { cb = Marshal.SizeOf(typeof(StartupInfo)), desktop = name };
            ProcessInformation info;
            if (!CreateProcessW(null, new StringBuilder(commandLine), IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, null, ref startup, out info))
                throw new Win32Exception();
            try
            {
                var clock = System.Diagnostics.Stopwatch.StartNew();
                while (WaitForSingleObject(info.process, 100) != 0)
                {
                    if (clock.ElapsedMilliseconds > timeoutMs)
                    {
                        TerminateProcess(info.process, 99);
                        WaitForSingleObject(info.process, 10000);
                        result.Killed = true;
                        break;
                    }
                    EnumDesktopWindows(desktop, (window, unused) =>
                    {
                        var texts = new List<string>();
                        EnumChildWindows(window, (child, unused2) =>
                        {
                            var text = new StringBuilder(1024);
                            GetWindowTextW(child, text, text.Capacity);
                            if (text.Length > 0) texts.Add(text.ToString());
                            return true;
                        }, IntPtr.Zero);
                        if (texts.Count > 0)
                        {
                            result.Texts.AddRange(texts);
                            PostMessageW(window, 0x0010, IntPtr.Zero, IntPtr.Zero);
                        }
                        return true;
                    }, IntPtr.Zero);
                }
                GetExitCodeProcess(info.process, out result.ExitCode);
            }
            finally
            {
                CloseHandle(info.thread);
                CloseHandle(info.process);
            }
        }
        finally
        {
            CloseDesktop(desktop);
        }
        return result;
    }
}
