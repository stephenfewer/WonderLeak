title:      Overview - Installation
desc:       WonderLeak Help
date:       2026/12/16
version:    1.5.0
template:   document
nav:        Overview __1__>Installation __2__


### Download

Check [WonderLeak Releases on GitHub](https://github.com/stephenfewer/WonderLeak/releases)
for available installers, portable archives and SHA-256 checksums. Choose the
download for your Windows architecture.

WonderLeak binaries are unsigned. Before running a downloaded file, compare
its SHA-256 hash with the checksum on the same release page. If the hashes
differ, discard the download. A matching checksum confirms the file matches
the release but does not establish an Authenticode publisher identity.

For example, run this command in PowerShell from your download folder,
substituting the name of the file you downloaded.

```powershell
Get-FileHash .\WonderLeak-1.5.0-x64-setup.exe -Algorithm SHA256
```

### Upgrading from 1.4.0

Version 1.5.0 installs for the current Windows user by default. Earlier
installers required administrator privileges. Check the destination folder
in setup if you already have a copy under Program Files. Install the desktop
application for the account you use with Visual Studio before installing
the [new extension](msvc_extension.md).

You can open existing `.wdls` sessions directly. After upgrading, Microsoft
Source Server is disabled. Review [symbol settings](../settings/symbols.md)
before enabling it for trusted PDBs.

### Install via CLI

You can silently install WonderLeak for the current user to a chosen directory:

```powershell
.\WonderLeak-1.5.0-x64-setup.exe `
  /CURRENTUSER `
  /VERYSILENT `
  /SUPPRESSMSGBOXES `
  /NORESTART `
  /DIR="C:\Tools\WonderLeak"
```

### Install via GUI

The installer displays the MIT license and the unsigned-release notice before
copying files. Choose an installation folder and optionally create desktop or
Start menu shortcuts. The verified Microsoft Visual C++ Redistributable task
is enabled on first install and may request elevation. When the VSIX launcher
is available, you can also select **Install the WonderLeak Visual Studio
extension** for [Visual Studio 2022 or 2026](msvc_extension.md).

WonderLeak installs per user by default. Portable archives contain the same
application files without the generated uninstaller or registry/file
associations. They also omit the Microsoft Visual C++ Redistributable installer.
Install the
[current x86 or x64 Visual C++ 2015–2022 Redistributable from Microsoft](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist?view=msvc-170)
that matches the portable distribution before running it on a clean machine.

Choose **Help → Release Notes** to read `RELEASE_NOTES.md`. Under
**Help → About**, choose **MIT License** or **Third Party Licenses** to
read `LICENSE.md` or `THIRD_PARTY_LICENSES.md`. Both distributions include
these files beside `WonderLeakGUI.exe`. The manual also lists the
[licenses for its own libraries](third_party_licenses.md).

Uninstall WonderLeak from Windows **Installed apps** or from its Start menu
entry. The uninstaller removes the packaged files, shortcuts, file
association, and application-path registration.

WonderLeak does not check for or install updates automatically. Visit the
[GitHub Releases page](https://github.com/stephenfewer/WonderLeak/releases)
explicitly when you want to check for a new version.
