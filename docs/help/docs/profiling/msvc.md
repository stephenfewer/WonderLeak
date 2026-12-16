title:      Profiling - Configure Microsoft Visual Studio
desc:       WonderLeak Help
date:       2026/07/27
version:    1.5.0
template:   document
nav:        Profiling __3__>Configure Microsoft Visual Studio __1__

To configure a project built by
[Microsoft Visual Studio](https://visualstudio.microsoft.com/), apply the
following settings to the target. A Visual Studio 2022 Debug configuration
normally provides suitable defaults, but verify them when stack quality is
important.

#### Win32 and Win64 Platform

In the `C/C++` -> `Code Generation` settings, for best results set the Runtime Library to be `Multi-threaded Debug DLL (/MDd)` for a Debug build or `Multi-threaded DLL (/MD)` for a Release build.

![](msvc_config1.png ""){: .noborder}

In the `C/C++` -> `General` settings, set `Debug Information Format` to be either `Program Database (/Zi)` or `Program Database for Edit And Continue (/ZI)`.

![](msvc_config2.png ""){: .noborder}

In the `Linker` -> `Debugging` settings, set `Generate Debug Info` to either `Generate Debug Information (/DEBUG)` or `Generate Debug Information optimized for sharing and publishing (/DEBUG:FULL)`.

![](msvc_config3.png ""){: .noborder}

#### Win32 Only 

For the Win32 platform you should ensure that the Frame Pointer Omission (FPO) optimization is disabled in order to allow WonderLeak to accurately capture stack traces.

![](msvc_config4.png ""){: .noborder}
