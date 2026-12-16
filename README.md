![WonderLeak logo](docs/help/logo.png)

# WonderLeak

WonderLeak is a native allocation profiler for Windows. It shows where your
program allocates memory and other resources, with call stacks and source
locations. Compare snapshots to see which allocations are still live.

[User manual](docs/help/docs/index.md) · [Release notes](RELEASE_NOTES.md) ·
[Build from source](docs/BUILD.md) ·
[CLI reference](docs/help/docs/integration/cli.md) · [Target API](docs/help/docs/integration/api.md)

![A heap allocation with its call stack and memory contents](docs/help/docs/welcome1.png)

## Getting started

Check [GitHub Releases](https://github.com/stephenfewer/WonderLeak/releases)
for available downloads. WonderLeak binaries are unsigned.
[Verify the SHA-256 checksum](docs/help/docs/overview/installation.md#download)
before running the software.

On 64-bit Windows, choose the x64 build to profile both x86 and x64 programs.
The x86 build profiles x86 programs only. The installer includes the Visual C++
runtime. For a portable build, install the matching [Microsoft Visual C++
Redistributable](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist?view=msvc-170).

Start `WonderLeakGUI.exe`, choose **New Session**, select an executable and
the allocation groups to record, then start profiling. Take a snapshot while
the program runs or enable a snapshot at termination.

You can also save a session from PowerShell and list allocations in its first
snapshot.

```powershell
.\WonderLeakCLI.exe --profile --session .\profile.wdls -- C:\work\MyApp.exe --my-app-argument
.\WonderLeakCLI.exe --query --session .\profile.wdls --verbose --list-allocations 1 --filter-none
```

After a query, `$LASTEXITCODE` is the number of items listed. Only `-1`
indicates a query failure. A successful profile returns zero by default.

For programmatic snapshots and custom allocators, see
[WonderLeakAPI.h](src/WonderLeakAPI.h) and the [API guide](docs/help/docs/integration/api.md).

## Compatibility

- WonderLeak targets Windows 11 with Windows 10 22H2 compatibility.
- The WonderLeak extension supports Visual Studio 2022 and 2026 (x64). Install
  the desktop application under the Windows account you use for Visual Studio.
  See [extension setup](docs/help/docs/overview/msvc_extension.md).
- WonderLeak tracks native Windows and Borland heap allocations, handles,
  TLS/FLS slots, critical sections and application-defined resources.
  Managed allocations and kernel-mode targets are outside its scope.
- Symbol formats include PDB, COFF, MAP, TDS/TD32 and a subset of PE/COFF
  DWARF 2–4. Optimizations and missing symbols can limit stack detail.
  See the guides for [Delphi](docs/help/docs/profiling/delphi.md) and
  [C++Builder](docs/help/docs/profiling/bcb.md).

WonderLeak debugs the target and injects a DLL. Use a disposable environment
for unfamiliar programs. Saved sessions can include command-line arguments,
environment overrides, paths and up to 256 bytes of live data per heap
allocation. Keep sessions and private symbols out of public reports.
Network access depends on your symbol and source server settings.
Microsoft Source Server execution requires explicit consent.

## Bugs and contributions

Maintenance and support are provided on a best-effort basis, with no
guaranteed response times or future releases.

[Open an issue](https://github.com/stephenfewer/WonderLeak/issues) for a
reproducible bug or suggestion. Leave out personal paths, private symbols,
sensitive logs and session files. [Report security issues privately](SECURITY.md).

Focused pull requests are welcome. The [contributor guide](AGENTS.md)
explains how to build and test your change and when to update the release
notes. Explain the change and what you tested. Only submit work you can
share under the MIT License.

## License and dependencies

The [MIT License](LICENSE.md) covers first-party code. Third-party components
retain their own terms. See the [application notices](THIRD_PARTY_LICENSES.md),
[help library notices](docs/help/docs/overview/third_party_licenses.md) and
[dependency inventory](DEPENDENCIES.json). The
[dependency update guide](docs/UPDATING_DEPENDENCIES.md) covers upstream
versions, local patches, lock files and validation.
