Version 1.5.0 (Unreleased)
----------------------------

WonderLeak is now open source under the MIT License. Version 1.5.0 improves
allocation counts, speeds up large snapshot comparisons and brings the
profiler to Visual Studio 2022 and 2026.

### Profiling and snapshots

 * Snapshots keep allocations from different call stacks separate even
   when their hashes collide. A stack depth of one captures the allocator.
   Use call stack hashes only within the session that produced them.
 * Fixed incorrect handle counts when the same handle was recorded twice.
   Failed heap reallocations now leave the original block intact.
 * Fixed hangs when several threads request snapshots at once. Snapshots
   filtered by thread now exclude handles belonging to other threads.
 * Comparing snapshots is faster when many allocations share a call stack
   or stack capture is off.
 * Snapshots with identical names now have separate tabs. Switching tabs
   clears the previous selection so you see details for the right snapshot.
 * Canceling a save or encountering a save error keeps the session open.
   Finish or cancel active profiling before closing WonderLeak.

### Symbols and source code

 * Debug builds no longer stop at a breakpoint when a module has no
   matching symbols. Profiling continues with unresolved frames.
 * Large MAP files load faster. Call stacks show more accurate C++Builder
   function names and can fall back to exported names when debug symbols
   are missing.
 * A new reader supports a subset of DWARF 2-4 embedded in PE/COFF files.
   DWARF 5, split DWARF and compressed debug sections are unsupported.
 * Long source lines open faster. Adding a WonderLeak-Ignore tag preserves
   the surrounding source text.

### Command line and Visual Studio

 * The CLI preserves quoted arguments and passes switches such as `--help`
   to the target when they follow its executable name. Scripts now get a
   failure exit code if the target cannot start.
 * The CLI used to undercount allocations that shared a call stack.
   The `--verbose --list-snapshots` output now counts each one. Default
   queries also show allocations when no source files are available.
 * Fixed startup hangs, resizing problems and lost messages containing
   non-ASCII characters in the Visual Studio tool window.

### Compatibility and upgrading

 * Read the release notes and licenses directly from the Help menu, even
   without a Markdown viewer. The installer and portable ZIP now include
   `RELEASE_NOTES.md`, `LICENSE.md` and `THIRD_PARTY_LICENSES.md`.
 * Existing JSON and MessagePack .wdls sessions open without conversion.
 * WonderLeak targets Windows 11 with Windows 10 22H2 compatibility. The
   x64 build profiles both x86 and x64 programs. The x86 build profiles
   x86 programs only. Portable ZIP users need the matching Microsoft
   Visual C++ Redistributable.
 * The VSIX includes the MIT license and supports Visual Studio 2022
   and 2026 (x64). Each version keeps its own WonderLeak settings.
   Run the desktop installer under the Windows account you use for
   Visual Studio. Extension support for Visual Studio 2017 and 2019
   has ended.
 * WonderLeak checks session and symbol data more strictly. Upgrading
   disables Microsoft Source Server because PDB files can contain commands.
   Enable it again only for trusted PDBs and source servers.
 * Activation and automatic update checks have been removed. The installer,
   application and VSIX are unsigned. Verify downloads against the SHA-256
   checksums published with each release at
   <https://github.com/stephenfewer/WonderLeak/releases>.

Version 1.4.0 (19 Sept 2022)
----------------------------

 * Remove license restrictions.

Version 1.3.0 (16 July 2021)
----------------------------

* VS: Ship an extension for Visual Studio 2017 and Visual Studio 2019.
* Core Bugfix: Under the Windows Sandbox, correctly access modules shared through vSMB.
* GUI Bugfix: Validate an environment variable to be in the form name=value.

Version 1.2.0 (5 July 2021)
---------------------------

 * Core: Only enable the default nosource exclude rule if source files are found.
 * Symbols: Support loading symbols from MAP files.
 * GUI Bugfix: Automatically check for an update at most once every 24 hours.
 * Hook Bugfix: Potential deadlock in call stack tracing.
 * Hook Bugfix: Win32 Delphi RTL uses FPO so call stack was missing entries.

Version 1.1.0 (30 June 2021)
----------------------------

 * Fixed a problem that left WonderLeak running while applying an update.

Version 1.0.0 (29 June 2021)
----------------------------

 * Initial Release.
