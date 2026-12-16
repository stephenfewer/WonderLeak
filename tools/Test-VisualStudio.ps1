#Requires -Version 7.2
[CmdletBinding()]
param(
	[Parameter(Mandatory)][ValidateSet("2022", "2026")][string]$VisualStudioVersion,
	[Parameter(Mandatory)][string]$ApplicationDirectory
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$major = if ($VisualStudioVersion -eq "2022") { 17 } else { 18 }
$hostName = "vs$VisualStudioVersion"
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$instance = & $vswhere -latest -version "[$major.0,$($major + 1).0)" -format json -requires Microsoft.VisualStudio.Component.VSSDK |
	ConvertFrom-Json
if (!$instance) { throw "Visual Studio $VisualStudioVersion with the extension development SDK is required." }
if (Get-Process devenv, WonderLeakGUI -ErrorAction SilentlyContinue)
{
	throw "Close Visual Studio and WonderLeak before running this test."
}

$app = (Resolve-Path -LiteralPath $ApplicationDirectory).Path
$exe = (Get-Item -LiteralPath "$app\WonderLeakGUI.exe").FullName
$vsix = Join-Path $app "WonderLeakVS.vsix"
& "$PSScriptRoot\Test-Vsix.ps1" -Path $vsix
$registration = "HKCU:\Software\WonderLeak\WonderLeak"
$temporary = !(Test-Path -LiteralPath $registration)
if (!$temporary)
{
	$installed = Get-Item -LiteralPath $registration
	if (($installed.GetValue("ApplicationPath64") ?? $installed.GetValue("ApplicationPath")) -ne $app)
	{
		throw "Use the registered WonderLeak directory or run under a separate Windows account."
	}
}

# Deploy the packaged bits directly into a dedicated experimental instance.
$suffix = "WonderLeakTest"
$devenv = Join-Path $instance.installationPath "Common7\IDE\devenv.exe"
$profileName = "$major.0_$($instance.instanceId)$suffix"
$extension = "$env:LOCALAPPDATA\Microsoft\VisualStudio\$profileName\Extensions\WonderLeak"
$work = (New-Item -ItemType Directory -Force -Path "$PSScriptRoot\..\build\_build\VisualStudio\$hostName").FullName
# Choose a settings profile before the first launch to avoid a hidden first-run dialog.
if (!(Test-Path -LiteralPath "$env:LOCALAPPDATA\Microsoft\VisualStudio\$profileName\privateregistry.bin"))
{
	$arguments = "/RootSuffix $suffix /ResetSettings General /NoSplash /Log `"$work\init.xml`" /Command File.Exit"
	$init = Start-Process $devenv -ArgumentList $arguments -WindowStyle Hidden -PassThru
	if (!$init.WaitForExit(120000) -or $init.ExitCode -ne 0) { throw "IDE initialization failed. See $work\init.xml." }
}
[IO.Compression.ZipFile]::ExtractToDirectory($vsix, $extension, $true)
$identity = ([xml](Get-Content -Raw -LiteralPath "$extension\extension.vsixmanifest")).PackageManifest.Metadata.Identity
& "$($instance.installationPath)\MSBuild\Current\Bin\MSBuild.exe" "$PSScriptRoot\Enable-TestVsix.targets" `
	"-property:IDEPath=$(Split-Path -Parent $devenv)" "-property:ExtensionId=$($identity.Id)" `
	"-property:ExtensionVersion=$($identity.Version)" -nodeReuse:false -verbosity:minimal
if ($LASTEXITCODE -ne 0) { throw "Failed to enable the packaged VSIX in $profileName." }
$setup = Start-Process $devenv -ArgumentList "/RootSuffix $suffix /UpdateConfiguration /Log `"$work\setup.xml`"" -WindowStyle Hidden -PassThru
if (!$setup.WaitForExit(120000) -or $setup.ExitCode -ne 0) { throw "IDE configuration failed. See $work\setup.xml." }

# Bind only to our devenv process. The default DTE object can refer to another IDE.
$interop = Join-Path $instance.installationPath "Common7\IDE\PublicAssemblies\Microsoft.VisualStudio.Interop.dll"
[void][Reflection.Assembly]::LoadFrom($interop)
Add-Type -ReferencedAssemblies $interop, "$PSHOME\ref\mscorlib.dll", "System.Runtime.InteropServices" -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;

public static class WonderLeakTestDte
{
	// Use the typed interface for the output pane. Its COM object doesn't
	// expose all Window properties through PowerShell's late binding.
	public static string ReadLog(object instance)
	{
		var dte = (EnvDTE.DTE)instance;
		var output = (EnvDTE.OutputWindow)dte.Windows.Item(EnvDTE.Constants.vsWindowKindOutput).Object;
		var doc = output.OutputWindowPanes.Item("WonderLeak").TextDocument;
		return doc.StartPoint.CreateEditPoint().GetText(doc.EndPoint);
	}

	[DllImport("ole32.dll", PreserveSig = false)]
	static extern void GetRunningObjectTable(int reserved, out IRunningObjectTable rot);
	[DllImport("ole32.dll", PreserveSig = false)]
	static extern void CreateBindCtx(uint reserved, out IBindCtx ctx);

	public static object Find(string moniker)
	{
		GetRunningObjectTable(0, out var rot);
		CreateBindCtx(0, out var ctx);
		rot.EnumRunning(out var list);
		var item = new IMoniker[1];
		while (list.Next(1, item, IntPtr.Zero) == 0)
		{
			string name;
			try { item[0].GetDisplayName(ctx, null, out name); }
			catch (COMException) { continue; }
			if (name != moniker) continue;
			rot.GetObject(item[0], out var dte);
			return dte;
		}
		return null;
	}
}
'@

function Invoke-IdeAction([scriptblock]$Action)
{
	# The shell can temporarily reject automation while a package is loading.
	$limit = [DateTime]::UtcNow.AddSeconds(30)
	while ($true)
	{
		try { return (& $Action) }
		catch
		{
			if ($_.Exception.GetBaseException().HResult -notin 0x80010001, 0x8001010A -or
				[DateTime]::UtcNow -ge $limit) { throw }
			Start-Sleep -Milliseconds 500
		}
	}
}

function Invoke-WonderLeakCommand([int]$Id)
{
	Invoke-IdeAction {
		$inValue = $null
		$outValue = $null
		$dte.Commands.Raise("{23273f6c-6c9e-4cf1-bb8d-707fd06c21ce}", $Id, [ref]$inValue, [ref]$outValue)
	}
}

@"
Microsoft Visual Studio Solution File, Format Version 12.00
# Visual Studio Version $major
Global
EndGlobal
"@ | Set-Content -LiteralPath "$work\Test.sln"

# The extension uses the desktop registration and shares its host-specific
# settings with the regular IDE, even when running under /RootSuffix.
$settings = "$env:LOCALAPPDATA\WonderLeak\settings.$hostName.json"
$original = if (Test-Path -LiteralPath $settings) { Get-Item -LiteralPath $settings }
if ($original)
{
	$timestamp = $original.LastWriteTimeUtc
	$bytes = [IO.File]::ReadAllBytes($settings)
}
$ide = $dte = $gui = $null
try
{
	if ($temporary)
	{
		New-Item -Path $registration -Force | Out-Null
		New-ItemProperty -LiteralPath $registration -Name ApplicationPath64 -Value $app | Out-Null
	}
	$arguments = "/RootSuffix $suffix /NoSplash /Log `"$work\launch.xml`" `"$work\Test.sln`""
	$ide = Start-Process $devenv -ArgumentList $arguments -WindowStyle Hidden -PassThru
	$ready = $false
	$deadline = [DateTime]::UtcNow.AddSeconds(120)
	while (!$ready -and !$ide.HasExited -and [DateTime]::UtcNow -lt $deadline)
	{
		Start-Sleep -Milliseconds 500
		try
		{
			$dte = [WonderLeakTestDte]::Find("!VisualStudio.DTE.$major.0:$($ide.Id)")
			# DTE can become visible before its Solution object is initialized.
			$ready = $dte -and $dte.Solution -and $dte.Solution.IsOpen
		}
		catch [Runtime.InteropServices.COMException] { continue }
	}
	if (!$ready -or ([version]$dte.Version).Major -ne $major)
	{
		throw "IDE startup failed. See $work\launch.xml."
	}

	Start-Sleep -Seconds 3
	Invoke-WonderLeakCommand 5003 # Show tool window
	$deadline = [DateTime]::UtcNow.AddSeconds(30)
	do
	{
		Start-Sleep -Milliseconds 500
		$child = Get-CimInstance Win32_Process -Filter "ParentProcessId=$($ide.Id) AND Name='WonderLeakGUI.exe'"
	} until ($child -or [DateTime]::UtcNow -ge $deadline)
	if (!$child -or $child.ExecutablePath -ne $exe -or $child.CommandLine -notmatch " --host $hostName --pipe ")
	{
		throw "The IDE did not start the expected hosted GUI. See $work\launch.xml."
	}
	$gui = [Diagnostics.Process]::GetProcessById($child.ProcessId)
	$null = $gui.Handle
	foreach ($id in 5001, 5004) # New session without building, Settings
	{
		Start-Sleep -Seconds 2
		Invoke-WonderLeakCommand $id
	}
	Start-Sleep -Seconds 2
	$log = Invoke-IdeAction { [WonderLeakTestDte]::ReadLog($dte) }
	if ($log -notmatch "Starting WonderLeak " -or
		$gui.HasExited -or !$gui.Responding -or !$ide.Responding)
	{
		throw "Expected a startup message in the WonderLeak output pane and a responsive GUI."
	}
}
finally
{
	try
	{
		if ($ide -and !$ide.HasExited)
		{
			if ($dte) { Invoke-IdeAction { $dte.Quit() } } else { $null = $ide.CloseMainWindow() }
			if (!$ide.WaitForExit(45000)) { throw "The experimental IDE did not exit." }
		}
		if ($gui -and !$gui.WaitForExit(15000)) { throw "The hosted GUI did not exit." }
	}
	finally
	{
		if ($temporary -and (Get-ItemPropertyValue -LiteralPath $registration -Name ApplicationPath64) -eq $app)
		{
			Remove-ItemProperty -LiteralPath $registration -Name ApplicationPath64
			$key = Get-Item -LiteralPath $registration
			if (!$key.ValueCount -and !$key.SubKeyCount) { Remove-Item -LiteralPath $registration }
		}
		if ($original)
		{
			[IO.File]::WriteAllBytes($settings, $bytes)
			[IO.File]::SetLastWriteTimeUtc($settings, $timestamp)
		}
		elseif (Test-Path -LiteralPath $settings) { Remove-Item -LiteralPath $settings }
	}
}
if ($ide.ExitCode -ne 0 -or $gui.ExitCode -ne 0) { throw "IDE or hosted GUI exited with an error." }
Write-Host "Packaged extension passed on Visual Studio $($instance.installationVersion) with --host $hostName."
