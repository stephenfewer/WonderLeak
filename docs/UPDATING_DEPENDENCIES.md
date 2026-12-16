# Updating third-party libraries

Run these commands from the repository root in PowerShell 7.2 or newer on
Windows. Use the [build guide](BUILD.md) and check the
[current CI recipe](../.github/workflows/validate-build.yml).

## Establish the baseline

```powershell
git status --short
.\tools\Test-DependencyInventory.ps1
.\tools\Invoke-DependencyAdvisoryScan.ps1
$deps = (Get-Content -Raw DEPENDENCIES.json | ConvertFrom-Json).dependencies
$deps | Format-Table id,version,ships,upstream -AutoSize
```

[DEPENDENCIES.json](../DEPENDENCIES.json) records the source, license, local
modifications and files for each component. The online OSV scan includes the
VSIX lock's transitive packages. It can miss commit-based and generic package
URLs. Also check upstream releases, advisories, license changes, open issues and
the code that uses each library. Record any baseline failures.

Prefer a compatible stable release. For projects maintained as snapshots,
review commits affecting the files we use. Resolve annotated tags to the commit
(the `^{}` line from `git ls-remote`). Keep the full commit ID. Discuss large
migrations with the owner. Treat compiler, SDK, CI action and installer updates
as separate decisions from library refreshes.

Cross-check release pages against registry metadata. This example looks up
documentation packages and checks NuGet packages within their current major
and minor versions.

```powershell
foreach ($dep in $deps) {
    if ($dep.purl -match '^pkg:(pypi|npm|nuget)/([^@]+)@') {
        $kind = $Matches[1]
        $name = $Matches[2]
        $version = switch ($kind) {
            'pypi' { (Invoke-RestMethod "https://pypi.org/pypi/$name/json").info.version }
            'npm' { (Invoke-RestMethod "https://registry.npmjs.org/$name/latest").version }
            'nuget' {
                $id = $name.ToLowerInvariant()
                $versions = (Invoke-RestMethod "https://api.nuget.org/v3-flatcontainer/$id/index.json").versions
                $line = ($dep.version.Split('.')[0..1] -join '.')
                $versions | Where-Object { $_.StartsWith("$line.") -and $_ -notmatch '-' } | Select-Object -Last 1
            }
        }
        "$name $($dep.version) -> $version"
    }
}
```

## Vendored source

Use a scratch checkout under ignored `build/_build`. Compare the previous
upstream revision with the local files first to identify patches. For example,
to review a proposed Detours revision, set `$candidate` to its full commit ID
and run the following.

```powershell
$dep = $deps | Where-Object id -eq 'detours'
$repo = 'build/_build/Detours-upstream'
git ls-remote $dep.upstream HEAD 'refs/tags/*'
git clone --no-checkout $dep.upstream $repo
git -C $repo diff --stat $dep.sourceRevision $candidate -- src LICENSE.md
git -C $repo checkout --detach $dep.sourceRevision
git diff --no-index --ignore-cr-at-eol lib/Detours/src/detours.cpp "$repo/src/detours.cpp"
git -C $repo checkout --detach $candidate
git ls-files lib/Detours
```

`git diff --no-index` exits 1 for differences. Inspect them before copying.
Use the tracked files as a starting list. Copy only required sources, headers
and notices. For large repositories, fetch individual files from
`https://raw.githubusercontent.com/<owner>/<repo>/<commit>/<path>`.
Review added and removed includes, update project files and their filters,
and reapply local changes deliberately.

| Component | Files and compatibility checks |
| --- | --- |
| Detours | Keep the existing subset of `src/` and license. Core and Hook both build it. Check both hook DLLs and termination snapshots. |
| cpp-base64 and nlohmann/json | Map upstream `base64.h` to `lib/base64/Base64.h`. Use the JSON single header and license. Test session round trips and malformed files. Preserve every historical `.wdls` fixture. |
| .NET runtime | Map the upstream root to `lib/dotnet/runtime`. Keep the three CLR headers and license. Check the interface IDs and method order used in `src/Hook/clr.cpp`. |
| LLVM | Map `llvm/include/llvm/Demangle` to `lib/LLVM/include/llvm/Demangle` and `llvm/lib/Demangle` to `lib/LLVM/llvm/lib/Demangle`. Use only Itanium and Microsoft sources. The generic dispatcher also needs Rust and D. Preserve the local static configuration header and review the MSVC changes in `MicrosoftDemangle.cpp`. Check `Symbols.cpp` and `SessionLLVMDemangle`. |
| readerwriterqueue | The local fork uses shared memory, fixed-width counters, named semaphores and cancellation. Compare changes to the two retained headers and port relevant fixes. Run TestIPC through the full suite. |
| Dear ImGui | Coordinate the docking tag, Win32/DX11 backends, C++ string helper, three bundled stb entries, ImPlot, memory editor and locally modified text editor. Check docking, plots and editors interactively. |
| Other adaptations | Review the spinner, Folly lock, udis86 decoder and Docnado against the recorded baseline. Preserve the local lock semantics, decoder bounds checks and renderer changes. |

## GUI updates and regression tests

Use the latest stable [docking tag](https://github.com/ocornut/imgui/wiki/Docking)
compatible with [ImPlot](https://github.com/epezent/implot/releases). Record its
peeled commit. Compare the files listed by `git ls-files lib/imgui` against that
commit, including both backends and the C++ helper. Refresh the three bundled
stb versions, revisions and hashes as well as the parent hash. Update the memory
editor from imgui_club. Diff ImGuiColorTextEdit against the recorded base and
port relevant fixes into the fork. Retain the local child-window ownership and
highlighting changes. Check the spinner's argument order against the new draw API.

Use the [GUI code map](GUI.md) to locate the affected views. Search
`src/GUI` and `test/TestGUI` for `imgui_internal.h`. Review dock tab hit
testing in `GuiWidgets.cpp` and tree state in `GuiAllocations.cpp`.
Check renamed enum values even when the code compiles.
For example, popup flags and mouse buttons used to share the same right-click
value. Preserve the color keys sent by older VSIX builds. The pipe thread queues
colors and only the render thread applies them. Keep the two plot axes and test
a wrap of the count and size buffers.

Run the full matrix below before and after the update. For focused reruns,
use these commands directly after the matching build with tests enabled.

```powershell
.\tools\Test-StartupSmoke.ps1 -Platform x64 -Configuration Debug
.\tools\Test-Gui.ps1 -Platform x64 -Configuration Debug
```

The startup check runs the shipping GUI with migrated and current settings.
The second script runs `TestGUI.exe`, compiled from the same project with
`WonderLeakGuiTests=true` and separate intermediates. Put input simulation
and assertions in `test/TestGUI/GuiChecks.cpp`. Keep observation points in
the views behind `WONDERLEAK_GUI_TEST`. Failures in the latest
scenario are logged under `build/_build/GuiChecks/<platform>/<configuration>`.
Pre-create the test settings JSON and put `--settings` after `--host`. A
missing file falls back to the user's normal settings. Only use copies of the
historical sessions. The hosted check uses the extension's C# window code and
real pipes with a hidden panel. The desktop checks copy UTF-8 source to an
in-memory clipboard, leaving the Windows clipboard alone.

Keep ImGui's ID conflict diagnostics enabled. Hover a group header, an
allocation and a call stack frame for several frames each. The GUI checks
expect one matching widget ID per hovered row. Right-click Allocation ID
and Symbol cells to verify that each context menu targets the correct
column, including when the pointer is over blank space in a cell.

Run the [packaged extension test](BUILD.md#test-the-packaged-visual-studio-extension)
in Visual Studio 2022 and 2026. For interactive debugging, use the steps below.
Close other hosted WonderLeak sessions and back up `settings.vs2022.json` and
`settings.vs2026.json` under `%LOCALAPPDATA%\WonderLeak` first. Each experimental
IDE shares its settings file with the corresponding regular IDE.

From VS 2022 Developer PowerShell, set `$range` to `[17.0,18.0)` for the
2022 host or `[18.0,19.0)` for 2026. Use an existing experimental suffix
such as `Exp` for both deployment and launch.

```powershell
$range = '[17.0,18.0)'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$ide = & $vswhere -latest -version $range -requires Microsoft.VisualStudio.Component.CoreEditor -format json |
    ConvertFrom-Json
if (!$ide) { throw "Visual Studio $range is not installed" }
$env:WONDERLEAK_DEBUG_GUI_DIR = (Resolve-Path build/x64/Debug).Path
msbuild.exe src/VS/WonderLeakVS.csproj -target:Rebuild -property:Platform=x64 `
    -property:Configuration=Debug "-property:SolutionDir=$PWD\" `
    "-property:DeployTargetInstanceId=$($ide.instanceId)" `
    -property:DeployExtension=true -property:VSSDKTargetPlatformRegRootSuffix=Exp
if ($LASTEXITCODE) { throw 'VSIX deployment failed' }
& "$($ide.installationPath)\Common7\IDE\devenv.exe" /RootSuffix Exp
```

Open the WonderLeak tool window, float and dock it, resize it, switch IDE
themes, open Settings and start a session without building. Check the Output
pane and source navigation. A hidden IDE can create the panel without laying
it out. Close the IDE, check that the hosted process exits and restore the
original settings.

Compare desktop and hosted views with the same target, settings, fonts and
display scaling. Review 100%, 150% and 200% when available, including a
detached window, non-ASCII source, keyboard shortcuts and right-click menus.
For `WonderLeak_1_4_0_x64.wdls`, expect 737 allocations totaling 184,521
bytes. Verify row selection, filters, source and memory, chart units, snapshot
comparison, save and reopen. Keep screenshots and local test logs out of Git.

## Documentation libraries

Edit the direct pins in `lib/docnado/requirements.in` as needed. Resolve
on Windows with Python 3.14 in a disposable environment. Use a separate,
fresh environment to validate the result.

```powershell
$work = Join-Path $PWD "build/_build/deps-$(New-Guid)"
python -m venv "$work/lock"
$python = "$work/lock/Scripts/python.exe"
& $python -m pip install pip-tools==7.6.0
Push-Location lib/docnado
try {
    & $python -m piptools compile --upgrade --generate-hashes --strip-extras `
        --no-emit-index-url --no-emit-trusted-host --output-file=requirements.txt requirements.in
    if ($LASTEXITCODE) { throw 'pip-compile failed' }
} finally {
    Pop-Location
}
.\tools\Invoke-Documentation.ps1 -VirtualEnvironment "$work/check" -OutputDirectory "$work/html"
```

If pip-compile adds `--no-index` to its generated comment, use the online
command above for a refresh. Reconcile **every** Python package in the
inventory, including additions and removals. Check the versioned notice links
and licenses. The lock is part of the `docnado` content hash.

For offline browser assets, obtain the exact npm tarball and verify its
`dist.integrity` before extracting. Copy `dist/css/bootstrap.min.css` from
`bootstrap` and `highlight.min.js` and `styles/github.min.css` from
`@highlightjs/cdn-assets`. Match the JS banner revision to the `highlight.js`
source tag. Preserve attribution and remove the contact email from the banner
for the release artifact check. Keep Font Awesome CSS and fonts together.

Replace old versioned files under `docs/help/style/static` and update
`docs/help/style/templates/base.html` and the
[help library notices](help/docs/overview/third_party_licenses.md).
Render again and check local asset links and code highlighting in the generated
help.

## Visual Studio extension

Build the shared VS 2022 and 2026 extension against the VS 2022 SDK and
.NET Framework 4.7.2. Review the resolved graph and OSV results to check
whether the SDK still needs the compile-only MessagePack override. After editing
`src/VS/WonderLeakVS.csproj`, run this once from VS 2022 Developer PowerShell
to regenerate the lock.

```powershell
msbuild.exe src/VS/WonderLeakVS.csproj -target:Restore -property:Platform=x86 `
    -property:Configuration=Debug -property:RestoreLockedMode=false -property:RestoreForceEvaluate=true
git diff -- src/VS/packages.lock.json
```

Update inventory entries for direct references. Use the ordinary locked
restore for validation. Inspect `tar -tf build/x64/Release/WonderLeakVS.vsix`
for unintended runtime assemblies.

## Reconcile and verify

1. Update `version`, `sourceRevision`, `purl`, paths, license, notices,
   modifications, usage and shipping status where applicable. Compare the
   [application notices](../THIRD_PARTY_LICENSES.md) with the native upstream notices.
2. Stage file additions and deletions. Keep scratch files outside the content
   paths. Run `.\tools\Test-DependencyInventory.ps1`. It reports all mismatched
   hashes. For a new copied component start with 64 zeroes as a placeholder.
   Check each diff before using the reported `found` value for `contentSha256`.
   The hash includes Git-normalized bytes **and paths**. A file hash alone
   cannot replace it. Check nested entries such as stb as well as their parent.
3. Run the following gates. Stage the verified debuggers with
   `.\tools\Acquire-ReleaseDependencies.ps1` first if needed.

```powershell
$ErrorActionPreference = 'Stop'
.\tools\Test-DependencyInventory.ps1
.\tools\Invoke-DependencyAdvisoryScan.ps1
.\tools\Test-SourcePolicy.ps1
.\tools\Invoke-Documentation.ps1
$version = (Get-Content -Raw release/package.json | ConvertFrom-Json).version
.\tools\Test-ReleaseMetadata.ps1 -ExpectedVersion $version
foreach ($arch in 'x86','x64') {
    $out = "build/_build/sbom/WonderLeak-$version-$arch.spdx.json"
    .\tools\Generate-Sbom.ps1 -Version $version -Architecture $arch -OutputPath $out
    foreach ($config in 'Debug','Release') {
        .\tools\Invoke-Build.ps1 -Platform $arch -Configuration $config -Rebuild
    }
}
```

The build runs the unfiltered integration suite, GUI startup, desktop and
hosted regression tests, and PE mitigation checks. Report exact results,
deferred upgrades and any skipped RAD Studio, interactive GUI or release
checks. Review the staged diff and
commit only the intended changes. SBOMs embed HEAD, so regenerate them after
committing if checking the final revision. Keep generated output out of Git.
