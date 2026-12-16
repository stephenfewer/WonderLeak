# WonderLeak contributor guide

This guide applies to the whole repository. WonderLeak is a native allocation
profiler for Windows with a standalone GUI, a CLI and a Visual Studio extension.

## Read first

- Read [README.md](README.md) and the first entry in [RELEASE_NOTES.md](RELEASE_NOTES.md).
  Apply the [release notes check](#release-notes-required) to every change.
- Check the current code and relevant issues. Discuss larger changes with the
  owner first. Keep local planning notes and internal review records private.
- Use [docs/BUILD.md](docs/BUILD.md) for prerequisites and local validation.
  The [build validation workflow](.github/workflows/validate-build.yml) defines
  the CI jobs and build matrix.
- Before changing externally visible behavior, read the manual sections on
  [supported targets](docs/help/docs/overview/supported_targets.md),
  [new sessions](docs/help/docs/application/new_session.md),
  [snapshots](docs/help/docs/application/snapshot.md),
  [the CLI](docs/help/docs/integration/cli.md) and
  [the target API](docs/help/docs/integration/api.md).

## Repository map

| Path | Responsibility |
| --- | --- |
| `src/Common/` | Win32 utilities, hashing, process security, locks, fixed-block shared-memory IPC and the DWARF reader |
| `src/Core/` | The `WonderLeakCore` static library. `Session` owns modules, backtraces and snapshots, compares snapshots and saves or loads `.wdls` files. `Snapshot` groups and filters allocations. `Settings` manages JSON preferences. |
| `src/Hook/` | `WonderLeakHook32.dll` and `WonderLeakHook64.dll` intercept Windows heap, handle, TLS, FLS, critical section and Borland allocations. They implement [WonderLeakAPI.h](src/WonderLeakAPI.h). |
| `src/Symbols/` | `WonderLeakSymbols.exe` uses DbgHelp for PDBs and export fallback. It also has readers for embedded PE/COFF DWARF, TDS, COFF and MAP symbols. |
| `src/GUI/` | Direct3D 11 and Dear ImGui views for standalone and hosted use. See the [GUI code and threading guide](docs/GUI.md). |
| `src/CLI/` | Profiling and query commands built around `Session` |
| `src/VS/` | C# VSIX that starts the hosted GUI, embeds its window and communicates over named pipes |
| `src/Tests/` | Integration test runner (`WonderLeakTests.exe`) |
| `test/` | Profiling fixtures, IPC and session tests, DWARF inputs and GUI checks |
| `docs/help/` | Docnado Markdown sources, images and HTML theme |
| `lib/` | Vendored sources. Treat these as read-only unless explicitly [updating a dependency](docs/UPDATING_DEPENDENCIES.md). |
| `build/` | Ignored binaries under `<platform>/<configuration>/` and intermediates under `_build/`. Keep both out of commits. |

## Process and data flow

`WonderLeakGUI.exe` or `WonderLeakCLI.exe` creates a Core `Session`. Core sets up
shared-memory IPC and uses Detours to launch the target under the Windows
debugger with the matching hook DLL. The hook records allocation metadata and
native call stacks for the enabled groups and sends snapshots and statistics
to Core. When profiling finishes, Core starts `WonderLeakSymbols.exe` as needed
for each module, receives symbols over IPC and builds snapshot groups and
filters. Sessions can be saved as JSON or MessagePack in `.wdls` files.

The x64 distribution ships both hook DLLs and profiles x64 and x86 targets.
The x86 distribution profiles x86 targets only.

## High-risk invariants

- Treat `src/WonderLeak.h`, `src/Common/ipc.h`, `src/Common/trace_common.h` and
  `src/Symbols/WonderLeakSymbols.h` as shared ABI contracts. Preserve explicit
  widths, packing, alignment, flexible payload layout, enum values, size
  assertions and opcode ordering. Validate changes on both x86 and x64.
- Hook code runs inside target processes, often under the loader lock or in
  allocator paths. Avoid normal heap allocation, unsafe `LoadLibrary` calls
  from `DllMain`, recursion into hooked APIs and lock-order inversions. Use
  `profiler_heap`, original function thunks, the existing optimization and
  frame pointer helpers, and established detour patterns.
- Take the termination snapshot before DLL teardown. Shutdown can kill
  threads while they hold profiler locks. Preserve the sequencing in
  [hook_internal.cpp](src/Hook/hook_internal.cpp).
- `Session` owns the profiling and IPC threads. `Symbols::load` manages a
  worker during symbol loading. Join owned threads. Avoid reacquiring
  `dynamic.mutex` through a helper while holding it and keep callbacks
  outside locks where the current pattern does so.
- Core often exposes non-owning pointers into maps and lists. Container
  changes can invalidate `ModuleInfo*`, `TRACE_BACKTRACE*` and
  `SnapshotMemoryLeak*`. Follow the ownership comments in the Core headers.
- When persistent `Session` fields change, update `Session::operator==`,
  nlohmann serialization, load-time validation and migrations, and the
  session tests. Never delete or rewrite `test/TestSession/sessions/*.wdls`.
  These files test backward compatibility.
- Keep public behavior consistent across the GUI, CLI, documentation,
  settings defaults and `src/WonderLeakAPI.h`.

## Build and test

Install the [build prerequisites](docs/BUILD.md#prerequisites) on Windows.
If the SDK debugging tools are missing, run
`.\tools\Acquire-ReleaseDependencies.ps1` first, as CI does. Run the build
from the repository root in PowerShell 7.2 or newer.

```powershell
.\tools\Invoke-Build.ps1 -Platform x64 -Configuration Debug -Rebuild
```

By default the script validates the toolchain, restores locked NuGet packages
and builds the solution and a separate `TestGUI.exe`. It then runs
[`Invoke-Tests.ps1`](tools/Invoke-Tests.ps1), which stages verified debugging
files and runs the integration suite, runner and CLI checks, GUI startup and
interaction tests, source policy checks and PE mitigation checks.

For changes to hooks, IPC, shared layouts, serialization, symbols, project
files or the public API, run all four CI combinations of `x86` and `x64`
with `Debug` and `Release`. Pass `x86` to the script for Win32 projects.
The x64 suite exercises both 64-bit and 32-bit targets. The x86 suite
exercises 32-bit targets only.

Ordinary builds and CI skip Delphi and C++Builder. To test them with RAD
Studio 22.0, add `-IncludeRadTests -RadStudioVersion 22.0`.

### Regression tests

Add regression coverage near the affected layer. Put hook and allocation
tests in a profiled fixture, serialization tests in `TestSession` and IPC tests
in `TestIPC`. Both `TestSession` and `TestIPC` use DWARF inputs from
`test/TestDwarf/`. Put GUI checks in `test/TestGUI/GuiChecks.cpp` and CLI
checks in `tools/Test-Cli.ps1`.

The [test runner](src/Tests/main.cpp) discovers fixture sources under `test/`
and runs each registered case directly unless the fixture sets `profile_only`.
For fixtures with allocation expectations, it profiles the entire executable
once per target architecture and checks the snapshots against the annotations.

`WonderLeakTests.exe /include <text>` filters fixture executable paths for
debugging. A filtered run deliberately returns failure even if every selected
test passes.

### Adding a C++ fixture case

1. Add a `TESTCASE_API` function in the appropriate `test/<project>/test.cpp`.
2. For allocation expectations, put `[TEST-BEGIN] ... [TEST-END]` on a single
   line near the allocation. Follow [TestWinHeap](test/TestWinHeap/test.cpp)
   for the type, source line and expected leak status.
3. Register the function in that file's `testcases[]` with `TC(...)`.

## Coding conventions

- Match the surrounding code and [.editorconfig](.editorconfig). C++ uses
  tabs, Allman braces, `snake_case` variables and parameters, and generally
  `camelCase` methods. Follow existing Win32 `A`/`W` API and UTF conversion patterns.
- MSVC projects use C++17 and normally include `src/Common/pch.h` first.
  Update the `.vcxproj` and `.vcxproj.filters` when adding or removing files.
  Register new projects in `WonderLeak.sln`.
- Prefer fixed-width integers in IPC and serialized structures. Check
  process-width values carefully at x86/x64 boundaries.
- Preserve Debug and Release behavior and security hardening. Do not weaken
  assertions or mitigations to make a test pass.
- Avoid broad formatting or vendored-library churn in functional changes.

## Documentation

Edit the manual in `docs/help/docs/`. Preserve Docnado metadata, navigation
order and relative image and link paths. When behavior, CLI switches, API
signatures, settings, profiling groups or symbol handling change, update the
relevant help pages and `README.md` where applicable.

With Python 3.14 on your path, run the same check as CI from the repository root.

```powershell
.\tools\Invoke-Documentation.ps1
```

The script sets up a virtual environment with locked dependencies, checks
for orphan pages and broken internal links, and renders the manual in
`build/_build/help-html/`. Check links in root-level Markdown separately.

## Release notes (required)

- Before committing or handing off any change, compare its user-visible
  effects with the first entry in `RELEASE_NOTES.md`. If a feature, fix,
  performance improvement, changed default, removal, compatibility change
  or upgrade step matters to users, update that entry in the same change.
  Do not wait for a version bump or a separate documentation request.
- Put user-visible changes in the `Version X.Y.Z (Unreleased)` section
  at the top. Preserve released entries. If a new section is needed, use
  the agreed development version and synchronize the version fields below.
  If the next version is undecided, flag the missing entry to the owner
  and provide proposed wording at handoff. Never invent a version or date.
- Write for someone deciding whether to upgrade. State what they can do,
  which symptom is fixed, or what action they must take. Group related
  changes into short bullets and revise existing bullets to avoid repeats.
  Omit internal refactors, CI and test changes with no user-visible effect.
- Before finalizing a release, review the history and net diff since the
  previous release tag against the notes. Add omissions and remove claims
  about changes that were reverted or never shipped.
- After editing the notes, run `.\tools\Test-ReleaseMetadata.ps1`.

## Releases

Releases are unsigned. Keep signing keys, signing tools and automatic updaters
out of the build and publication flow. Run `.\tools\Invoke-ReleaseCandidate.ps1`
from a clean checkout for a local rehearsal. Only the repository owner
publishes, by manually dispatching [Unsigned Release](.github/workflows/release.yml)
on `main` with `publish` enabled.

Release output must come from the exact public commit, use verified staged
dependencies, preserve source-path privacy, and include checksums, per-architecture
SPDX SBOMs, provenance, PDBs, the installer, and the VSIX.

Keep the following in sync when changing versions.

- `src/WonderLeakApplication.h`
- `src/VS/Properties/AssemblyInfo.cs`
- The identity version and release notes URL in `src/VS/source.extension.vsixmanifest`
- `release/package.json` and the release defaults in `tools/` and `.github/workflows/release.yml`
- The `version:` field in every `docs/help/docs/**/*.md`
- The first entry in `RELEASE_NOTES.md`, including the unsigned notice and
  compatibility notes required by `tools/Test-ReleaseMetadata.ps1`. Replace
  `Unreleased` with the actual `yyyy-MM-dd` date before publication.

## Handoff

Report exactly which platforms and configurations you built and tested.
Call out any skipped Embarcadero, documentation, GUI or release-only validation.
State what the release notes cover or why no update was needed.
