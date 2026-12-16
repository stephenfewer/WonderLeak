#ifndef StageRoot
  #error StageRoot must identify the audited application staging directory.
#endif
#ifndef DependencyRoot
  #error DependencyRoot must identify the verified release dependencies.
#endif
#ifndef OutputRoot
  #error OutputRoot must identify the installer output directory.
#endif
#ifndef Architecture
  #error Architecture must be x86 or x64.
#endif
#ifndef AppVersion
  #error AppVersion must identify the release version.
#endif

#define AppId "{4D265435-7BF1-49AC-9437-2D637AC6F475}"
#define TestAppId "{4D265435-7BF1-49AC-9437-2D637AC6F475}-ReleaseTest"
#define AppName "WonderLeak"
#define AppPublisher "WonderLeak"
#define RepositoryUrl "https://github.com/stephenfewer/WonderLeak/"

#if Architecture == "x64"
  #define ArchitectureDisplay "64 bit"
  #define RegistryValueName "ApplicationPath64"
  #define RedistributableName "vc_redist.x64.exe"
#elif Architecture == "x86"
  #define ArchitectureDisplay "32 bit"
  #define RegistryValueName "ApplicationPath"
  #define RedistributableName "vc_redist.x86.exe"
#else
  #error Unsupported Architecture value.
#endif

[Setup]
AppId={code:GetApplicationId}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion} ({#ArchitectureDisplay})
AppPublisher={#AppPublisher}
AppPublisherURL={#RepositoryUrl}
AppSupportURL={#RepositoryUrl}issues
AppCopyright=Copyright (c) 2026 WonderLeak contributors
VersionInfoCompany={#AppPublisher}
VersionInfoCopyright=Copyright (c) 2026 WonderLeak contributors
VersionInfoDescription=WonderLeak unsigned installer
VersionInfoProductName={#AppName}
VersionInfoProductVersion={#AppVersion}
VersionInfoTextVersion={#AppVersion}
VersionInfoVersion={#AppVersion}.0
DefaultDirName={autopf}\WonderLeak
DefaultGroupName=WonderLeak
DisableProgramGroupPage=yes
LicenseFile={#StageRoot}\LICENSE.md
InfoBeforeFile={#StageRoot}\UNSIGNED-RELEASE.txt
OutputDir={#OutputRoot}
OutputBaseFilename=WonderLeak-{#AppVersion}-{#Architecture}-setup
MinVersion=10.0
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
ChangesAssociations=yes
CloseApplications=yes
CloseApplicationsFilter=WonderLeak*.exe,WonderLeak*.dll
DirExistsWarning=auto
UsePreviousAppDir=yes
UsePreviousLanguage=no
UsePreviousPrivileges=no
Compression=lzma2/ultra64
CompressionThreads=1
SolidCompression=yes
TimeStampsInUTC=yes
TouchDate=none
WizardImageFile={#SourcePath}\WizModernImage-IS.bmp
WizardSmallImageFile={#SourcePath}\WizModernSmallImage-IS.bmp
UninstallDisplayIcon={app}\WonderLeakGUI.exe

#if Architecture == "x64"
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#else
ArchitecturesAllowed=x86compatible
#endif

[Languages]
Name: english; MessagesFile: compiler:Default.isl

[Tasks]
Name: desktopicon; Description: "Create a &desktop icon"
Name: startmenu; Description: "Create &Start menu icons"
Name: installvcredist; Description: "Install the Microsoft Visual C++ Redistributable"; Flags: checkedonce
Name: installvsix; Description: "Install the WonderLeak Visual Studio extension"; Flags: unchecked; Check: IsVisualStudioAvailable

[Files]
Source: "{#StageRoot}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs notimestamp
Source: "{#DependencyRoot}\{#Architecture}\{#RedistributableName}"; DestDir: "{tmp}"; Flags: ignoreversion deleteafterinstall notimestamp; Tasks: installvcredist

[Icons]
Name: "{group}\WonderLeak"; Filename: "{app}\WonderLeakGUI.exe"; WorkingDir: "{app}"; Tasks: startmenu
Name: "{group}\WonderLeak Help"; Filename: "{app}\help\index.html"; Tasks: startmenu
Name: "{group}\WonderLeak on GitHub"; Filename: "{#RepositoryUrl}"; Tasks: startmenu
Name: "{group}\Uninstall WonderLeak"; Filename: "{uninstallexe}"; Tasks: startmenu
Name: "{autodesktop}\WonderLeak"; Filename: "{app}\WonderLeakGUI.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{tmp}\{#RedistributableName}"; Parameters: "/install /quiet /norestart"; StatusMsg: "Installing the Microsoft Visual C++ Redistributable..."; Tasks: installvcredist
Filename: "{app}\WonderLeakVS.vsix"; WorkingDir: "{app}"; StatusMsg: "Installing the WonderLeak Visual Studio extension..."; Flags: shellexec waituntilterminated; Tasks: installvsix
Filename: "{app}\WonderLeakGUI.exe"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,WonderLeak}"; Flags: nowait postinstall skipifsilent

[Registry]
Root: HKCU; Subkey: "Software\WonderLeak\WonderLeak"; ValueType: string; ValueName: "{#RegistryValueName}"; ValueData: "{app}"; Flags: uninsdeletevalue; Check: not IsReleaseTest
Root: HKCU; Subkey: "Software\Classes\.wdls"; ValueType: string; ValueData: "WonderLeakSession"; Flags: uninsdeletekey; Check: not IsReleaseTest
Root: HKCU; Subkey: "Software\Classes\WonderLeakSession"; ValueType: string; ValueData: "WonderLeak Session"; Flags: uninsdeletekey; Check: not IsReleaseTest
Root: HKCU; Subkey: "Software\Classes\WonderLeakSession\DefaultIcon"; ValueType: string; ValueData: """{app}\WonderLeakGUI.exe"",1"; Check: not IsReleaseTest
Root: HKCU; Subkey: "Software\Classes\WonderLeakSession\shell\open\command"; ValueType: string; ValueData: """{app}\WonderLeakGUI.exe"" --session ""%1"""; Check: not IsReleaseTest
Root: HKCU; Subkey: "Software\Classes\Applications\WonderLeakGUI.exe\shell\open\command"; ValueType: string; ValueData: """{app}\WonderLeakGUI.exe"" --session ""%1"""; Flags: uninsdeletekey; Check: not IsReleaseTest

[Code]
function IsReleaseTest: Boolean;
var
  Index: Integer;
begin
  Result := False;
  for Index := 1 to ParamCount do
  begin
    if CompareText(ParamStr(Index), '/RELEASETEST') = 0 then
    begin
      Result := True;
      Exit;
    end;
  end;
end;

function GetApplicationId(Param: String): String;
begin
  if IsReleaseTest then
    Result := '{#TestAppId}'
  else
    Result := '{#AppId}';
end;

function IsVisualStudioAvailable: Boolean;
var
  Launcher: String;
begin
  Result := RegQueryStringValue(
    HKEY_CLASSES_ROOT,
    '.vsix\OpenWithProgids',
    'VisualStudio.Launcher.vsix',
    Launcher
  );
end;
