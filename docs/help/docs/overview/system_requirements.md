title:      Overview - System Requirements
desc:       WonderLeak Help
date:       2026/07/27
version:    1.5.0
template:   document
nav:        Overview __1__>System Requirements __1__

WonderLeak 1.5.0 targets Windows 11 with Windows 10 22H2 compatibility.
It is available as
64-bit (x64) and 32-bit (x86) distributions. The x64 distribution profiles
both x64 and x86 native targets, while the x86 distribution profiles x86
targets only. On 64-bit Windows, install only the x64 distribution unless you
have a specific reason to run the x86 user interface.

The standalone GUI and CLI profile native user-mode applications. Managed
allocations and kernel-mode targets are not supported.

WonderLeak's GUI, CLI and symbol helper require the Microsoft
Visual C++ 2015–2022 Redistributable for the distribution architecture. The
installer includes the runtime and enables its installation by default on
first install. For a portable installation, download and install a
[current matching-architecture redistributable from Microsoft](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist?view=msvc-170)
before running WonderLeak on a clean machine.

The [Visual Studio extension](msvc_extension.md) supports x64 editions of
Visual Studio 2022 (17.x) and Visual Studio 2026 (18.x). You can use the
standalone GUI and CLI to profile native programs built with other toolchains
or earlier Visual Studio versions.
