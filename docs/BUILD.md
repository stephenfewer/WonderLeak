# Building WonderLeak

## Prerequisites

Use Git and PowerShell 7.2 or newer on Windows. The repository includes the
vendored sources. Install Visual Studio 2022 17.14 with the following components.

- Desktop development with C++ and MSVC v143 for x86 and x64
- Visual Studio extension development
- Windows 11 SDK 10.0.26100.0 with Debugging Tools for Windows
- .NET Framework 4.7.2 SDK and targeting pack

Install [rustup](https://rustup.rs/). The first Rust command in the repository
selects Rust 1.94.1 and the targets in [rust-toolchain.toml](../rust-toolchain.toml).

## Build and test

Run this command from the repository root in PowerShell.

```powershell
.\tools\Invoke-Build.ps1 -Platform x64 -Configuration Debug -Rebuild
```

The script restores the locked NuGet packages, builds the solution, stages
the debugging files and runs the integration tests and GUI startup check.
If you don't have the SDK debugging tools, run
`.\tools\Acquire-ReleaseDependencies.ps1` first to download and stage them.

Choose `x86` or `x64` and `Debug` or `Release`. Binaries go to
`build/<platform>/<configuration>`. The x64 suite profiles both x86 and x64
targets. The x86 suite profiles x86 targets only.

### Optional tests

- With the Delphi and C++Builder compilers installed, add
  `-IncludeRadTests -RadStudioVersion 22.0` to the build command.
- Run `.\test\TestDwarf\Generate-Fixtures.ps1` to rebuild and compare the
  Rust DWARF parser inputs. The tests read these files without executing them.
- Keep the `.wdls` files in `test/TestSession/sessions` unchanged. The loader
  tests use them to check compatibility with earlier versions of WonderLeak.

### Debug the Visual Studio extension

After an x64 Debug build, start Visual Studio from a Developer PowerShell
prompt at the repository root.

```powershell
$env:WONDERLEAK_DEBUG_GUI_DIR = (Resolve-Path .\build\x64\Debug).Path
devenv.exe .\WonderLeak.sln
```

Set WonderLeakVS as the startup project and run it in the experimental
instance. Choose **Extensions → WonderLeak → Show WonderLeak Tool Window**.
For an x86 Debug build, use `build\x86\Debug`. The Release extension uses
the desktop application's per-user registration.

### Test the packaged Visual Studio extension

Extract the x64 portable ZIP. Close Visual Studio and WonderLeak, then
run each command on a Windows desktop with the corresponding IDE and
its Visual Studio extension development workload installed.
Set `$app` to the folder containing `WonderLeakGUI.exe`
and `WonderLeakVS.vsix`.

```powershell
$app = 'C:\work\WonderLeak-1.5.0-x64'
.\tools\Test-VisualStudio.ps1 -VisualStudioVersion 2022 -ApplicationDirectory $app
.\tools\Test-VisualStudio.ps1 -VisualStudioVersion 2026 -ApplicationDirectory $app
```

The test deploys the packaged VSIX to a dedicated `WonderLeakTest`
experimental instance. It opens the tool window, invokes New Session
Without Building and Settings, checks the startup log and verifies that
the hosted GUI exits with the IDE. Logs go to `build\_build\VisualStudio`.

Use the installed application directory if WonderLeak is already registered
for this account. Otherwise the test temporarily registers the extracted
application. It restores the host's WonderLeak settings on exit. The
experimental instance remains available for follow-up testing.

## Help and local packages

With Python 3.14 on your path, run `.\tools\Invoke-Documentation.ps1` to
check the manual and render HTML in `build\_build\help-html`.

To build unsigned x86 and x64 packages from a clean checkout, run
`.\tools\Invoke-ReleaseCandidate.ps1`. The script downloads the pinned
packaging tools and writes the packages to `build\_release`.
