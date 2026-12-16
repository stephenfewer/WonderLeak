# Working on the WonderLeak GUI

The desktop app and Visual Studio extension run the same native renderer.
Start at [gui.h](../src/GUI/gui.h) for the interface used by the Win32
entry point and the hosted command bridge. The implementation lives in
[`src/GUI`](../src/GUI).

| File | Responsibility |
| --- | --- |
| `gui.cpp` | Initialization, frame order, docking, menu, log, hosted commands and shutdown |
| `GuiFiles.cpp` | Open, save, background loading and closing session tabs |
| `GuiProfiling.cpp` | New Session, progress windows, profiling controls and ImPlot charts |
| `GuiSession.cpp` | Session window, snapshot tabs, comparisons and module table |
| `GuiAllocations.cpp` | Grouping, sorting, clipping, row selection and allocation menus |
| `GuiCallStack.cpp` | Stack frames, frame menus and source navigation |
| `GuiDetails.cpp` | Memory and source editors |
| `GuiSettings.cpp` | Settings, About, release notes and license dialogs |
| `GuiStyle.cpp` | Fonts, colors, editor palettes and Visual Studio theme mapping |
| `GuiWidgets.cpp` | Shared controls, filters and table helpers |

## State and threading

Keep helpers local to the implementing file. Declare calls between modules in
`GuiInternal.h` or shared widget operations in `GuiWidgets.h`. Register new
files in both `WonderLeakGUI.vcxproj` and its filters file.

`gui.cpp` owns one `Gui::State`. Pass a reference to the view, or just the
theme or session it needs. Keep tab-specific data in `SessionState` and
snapshot-specific data in `SnapshotState` in `GuiSession.h`. The current tab
points into a list. Removing one tab must preserve all surviving node addresses.
Always pass the session being saved to `saveSession`. Closing an unsaved
background tab can open Save As while another session is active.
After a comparison or deletion, stop iterating over the changed snapshot vector.

`gui_main` holds `sessions_mutex` while drawing. Avoid acquiring it again in
a view. Hosted theme changes are queued under that lock and applied by the
render thread. Each file load owns its cancellation flag and future in a
stable list node. Workers only load Core sessions. The render thread collects
results and updates the UI and recent files. Shutdown cancels pending loads
and waits for completion outside the lock.

ImGui uses a separate ID stack for each window. Scope each load's controls
inside the loading window using the address of its list node. Paths can
repeat. The GUI checks draw two loads of one file in the same frame and
verify that their Cancel buttons have distinct IDs.

Several loaders can request the same missing preference at once. Settings
getters can insert defaults into the shared JSON. Keep those operations
under the settings mutex. The concurrent-load test starts with an empty
Symbols section and checks the saved profile and tab titles.

## Regression checks

Follow the [GUI test recipe](UPDATING_DEPENDENCIES.md#gui-updates-and-regression-tests).
The shipping GUI runs the startup checks. The separate `TestGUI` build adds
[`GuiChecks.cpp`](../test/TestGUI/GuiChecks.cpp) to exercise the same views
with isolated settings and session copies. In that build the Save As picker
returns a path in the test working directory. The test saves a background
tab and reloads the file without adding it to Windows Recent Documents.
