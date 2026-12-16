title:      Overview - Visual Studio Extension
desc:       WonderLeak Help
date:       2026/12/16
version:    1.5.0
template:   document
nav:        Overview __1__>Visual Studio Extension __5__

The same WonderLeak extension works with Visual Studio 2022 (17.x) and
Visual Studio 2026 (18.x) on x64, including Community, Professional and
Enterprise editions.

Run the WonderLeak desktop [installer](installation.md) under the Windows
account you use for Visual Studio. Select the Visual Studio extension task
during setup, or install `WonderLeak-1.5.0.vsix` separately afterwards.
If you have both versions of Visual Studio, select each one you want to use
in the VSIX Installer. Each version keeps its own WonderLeak settings.

The extension locates the GUI using the registration created by the desktop
installer. Unpacking the portable ZIP or installing only the VSIX does not
create this registration.

### Verify the extension

The extension is unsigned and includes the MIT license. If you download
`WonderLeak-1.5.0.vsix` separately, [verify its SHA-256 hash](installation.md#download)
against the entry in `WonderLeak-1.5.0-x64-SHA256SUMS.txt` before opening it.
Use that list for the standalone download even if you run the x86 desktop application.

If you install the bundled `WonderLeakVS.vsix`, verify the installer or ZIP
for your architecture. The x86 bundle can contain a different build of the
same extension. Its individual hash is in `PACKAGE-MANIFEST.json` beside the
installed application.

### Open the tool window

![](msvc_extension1.png ""){: .noborder}

In Visual Studio, choose **Extensions → WonderLeak → Show WonderLeak Tool Window**.

The WonderLeak tool window shows the Call Stack and Memory panes side by side
by default. You can float or dock the tool window in Visual Studio. WonderLeak
sends log messages to the Visual Studio Output window and opens available
source files in the Visual Studio editor.

![](msvc_extension2.png ""){: .noborder}

* **File Open...** - Display an open dialog box to open a previously saved WonderLeak session.
* **File Save...** -  Save the current WonderLeak session.
* **File Save As...** - Save the current WonderLeak session as a new file.
* **Start New Session...** - Builds the current active solution configuration and then displays the [New Session](../application/new_session.md) dialog to configure and start a new profiling session.
* **Start New Session Without Building...** - Display the [New Session](../application/new_session.md) dialog to configure and start a new profiling session.
* **Show WonderLeak Tool Window...** - Shows the main WonderLeak tool window.
* **Settings...** - Display the WonderLeak [Settings](../settings/application.md) dialog.
* **View Help...** - View the WonderLeak help documentation.
* **About** - Display the WonderLeak about dialog.
