#Requires -Version 7.2
[CmdletBinding()]
param(
	[ValidateSet("x86", "x64")]
	[string]$Platform = "x64",
	[ValidateSet("Debug", "Release")]
	[string]$Configuration = "Debug"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$repository = (Resolve-Path "$PSScriptRoot\..").Path
$output = Join-Path $repository "build\$Platform\$Configuration"
$work = Join-Path $repository "build\_build\GuiChecks\$Platform\$Configuration"
New-Item $work -ItemType Directory -Force | Out-Null
$settings = Join-Path $work "settings.json"
$stderr = Join-Path $work "checks.log"
$executable = Join-Path $output "TestGUI.exe"

function Start-TestGui([string[]]$Options, [bool]$Dark = $true)
{
	# Create the file first. The Settings constructor ignores a missing path.
	# Place --settings after --host so neither regular profile is selected.
	@{ UI = @{ Theme = @{ Dark = $Dark }; ShowNewSession = $true } } |
		ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $settings
	$arguments = @("--startup-smoke")
	if ($Options[0] -eq "--host")
	{
		$arguments += $Options
		$Options = @()
	}
	$arguments += @("--settings", """$settings""") + $Options
	return Start-Process -FilePath $executable -ArgumentList $arguments -WindowStyle Hidden `
		-WorkingDirectory $work -RedirectStandardError $stderr -PassThru
}

function Assert-GuiExit([Diagnostics.Process]$Process)
{
	if (!$Process.WaitForExit(60000))
	{
		$Process.Kill()
		throw "GUI test timed out. See $stderr"
	}
	$log = Get-Content -Raw -LiteralPath $stderr
	if ($Process.ExitCode -ne 0 -or !$log -or $log -notmatch 'GUI checks passed')
	{
		throw "GUI test failed with exit code $($Process.ExitCode). $log"
	}
}

function Send-Command($Stream, $Command)
{
	$bytes = [Text.Encoding]::UTF8.GetBytes(($Command | ConvertTo-Json -Depth 5 -Compress))
	$Stream.Write([BitConverter]::GetBytes($bytes.Length), 0, 4)
	$Stream.Write($bytes, 0, $bytes.Length)
}

function Wait-HostTask($Task)
{
	# Keep the panel's Win32 message queue responsive while the child renders.
	while (!$Task.IsCompleted)
	{
		[Windows.Forms.Application]::DoEvents()
		if ($child.HasExited -or [DateTime]::UtcNow -gt $deadline)
		{
			throw "Hosted GUI did not respond. $(Get-Content -Raw $stderr)"
		}
		Start-Sleep -Milliseconds 10
	}
	return $Task.GetAwaiter().GetResult()
}

function Read-HostBytes([int]$Size)
{
	$bytes = [byte[]]::new($Size)
	$offset = 0
	while ($offset -lt $Size)
	{
		$count = Wait-HostTask ($incoming.ReadAsync($bytes, $offset, $Size - $offset))
		if ($count -eq 0) { throw "Unexpected end of hosted messages. $(Get-Content -Raw $stderr)" }
		$offset += $count
	}
	return ,$bytes
}

function Read-HostMessage
{
	$length = [BitConverter]::ToInt32((Read-HostBytes 4), 0)
	if ($length -le 0 -or $length -gt 16MB) { throw "Invalid hosted message length." }
	return [Text.Encoding]::UTF8.GetString((Read-HostBytes $length)) | ConvertFrom-Json
}

Add-Type -AssemblyName System.Windows.Forms
Add-Type -Path "$repository\src\VS\EmbeddedWindow.cs"
Add-Type -ReferencedAssemblies System.Windows.Forms,System.Windows.Forms.Primitives -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Windows.Forms;
public sealed class GuiTestWindow : NativeWindow
{
    [DllImport("user32.dll")]
    public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);

    public GuiTestWindow() { CreateHandle(new CreateParams()); }

    protected override void WndProc(ref Message message)
    {
        if (message.Msg == 0x0010)
        {
            message.Result = new IntPtr(1); // Cancel WM_CLOSE.
            return;
        }
        base.WndProc(ref message);
    }
}
'@

function Test-HostCancellation
{
	$window = [GuiTestWindow]::new()
	try
	{
		if ([WonderLeakVS.EmbeddedWindow]::RequestClose($window.Handle)) { throw "Ignored a cancelled GUI close." }
	}
	finally { $window.DestroyHandle() }

	# Only the log pipe connects. The extension must wait for the command pipe
	# before sending the theme, and time out if the GUI never connects it.
	$name = [Guid]::NewGuid().ToString("N")
	$flags = [IO.Pipes.PipeOptions]::Asynchronous -bor [IO.Pipes.PipeOptions]::CurrentUserOnly
	$incoming = [IO.Pipes.NamedPipeServerStream]::new("${name}_in", "In", 1, "Byte", $flags)
	$outgoing = [IO.Pipes.NamedPipeServerStream]::new("${name}_out", "Out", 1, "Byte", $flags)
	$client = [IO.Pipes.NamedPipeClientStream]::new(".", "${name}_in", "Out", $flags)
	$process = [Diagnostics.Process]::GetCurrentProcess()
	try
	{
		$client.Connect(1000)
		$task = [WonderLeakVS.EmbeddedWindow]::WaitForWindowAsync(
			$process, $incoming, $outgoing, [TimeSpan]::FromMilliseconds(100))
		$task.GetAwaiter().GetResult()
		throw "Host accepted a partial connection."
	}
	catch [TimeoutException] {}
	finally
	{
		$client.Dispose()
		$outgoing.Dispose()
		$incoming.Dispose()
		$process.Dispose()
	}
}

function Test-EmbeddedGui([string]$DteVersion, [string]$ExpectedHost, [bool]$CloseWindow)
{
	$hostName = [WonderLeakVS.EmbeddedWindow]::GetHostName($DteVersion)
	if ($hostName -cne $ExpectedHost) { throw "DTE $DteVersion selected '$hostName' instead of '$ExpectedHost'." }

	# Use system-aware pixel coordinates, matching the GUI manifest.
	$previousDpi = [GuiTestWindow]::SetThreadDpiAwarenessContext([IntPtr](-2))
	$panel = [Windows.Forms.Panel]::new()
	$name = [Guid]::NewGuid().ToString("N")
	$flags = [IO.Pipes.PipeOptions]::Asynchronous -bor [IO.Pipes.PipeOptions]::CurrentUserOnly
	$incoming = [IO.Pipes.NamedPipeServerStream]::new("WonderLeak_${name}_in", "In", 1, "Byte", $flags)
	$outgoing = [IO.Pipes.NamedPipeServerStream]::new("WonderLeak_${name}_out", "Out", 1, "Byte", $flags)
	$child = $null
	try
	{
		$deadline = [DateTime]::UtcNow.AddSeconds(30)
		$child = Start-TestGui @("--host", $hostName, "--pipe", $name)
		$handle = Wait-HostTask ([WonderLeakVS.EmbeddedWindow]::WaitForWindowAsync(
			$child, $incoming, $outgoing, [TimeSpan]::FromSeconds(30)))
		if (!$incoming.IsConnected -or !$outgoing.IsConnected) { throw "Host returned before both GUI pipes connected." }
		$hello = Read-HostMessage
		if ($hello.Command -ne "Log" -or $hello.Log.Text -notlike "Starting WonderLeak*")
		{
			throw "Missing extension startup log."
		}

		[WonderLeakVS.EmbeddedWindow]::Attach($handle, $panel.Handle)
		[WonderLeakVS.EmbeddedWindow]::Resize($handle, 1280, 800)
		Send-Command $outgoing @{ Command = "Theme"; Theme = @{ Colors = @{ ImGuiCol_TabActive = -1 } } }
		Send-Command $outgoing @{
			Command = "NewSessionCustom"
			NewSessionCustom = @{
				Target = "$output\TestWinHeap32.exe"
				Arguments = "hosted argument"
				Directory = $output
				Environment = ""
			}
		}
		$messages = [Collections.Generic.HashSet[string]]::new()
		foreach ($index in 1..16)
		{
			$log = Read-HostMessage
			if ($log.Command -ne "Log" -or $log.Log.Text -notmatch '^worker [12] [0-7]$' -or !$messages.Add($log.Log.Text))
			{
				throw "Concurrent log messages lost their boundaries."
			}
		}
		$ready = Read-HostMessage
		if ($ready.Command -ne "Log" -or $ready.Log.Text -ne "hosted ready")
		{
			throw "Hosted new session command failed."
		}

		[WonderLeakVS.EmbeddedWindow]::Resize($handle, 1024, 720)
		Send-Command $outgoing @{
			Command = "Theme"
			Theme = @{ Colors = @{
				ImGuiCol_TabActive = 0xFF112233
				ImGuiCol_TabUnfocused = 0xFF445566
				ImGuiCol_TabUnfocusedActive = 0xFF778899
				ImGuiCol_NavHighlight = 0xFF010203
			} }
		}
		Send-Command $outgoing @{ Command = "Settings" }
		$open = Read-HostMessage
		if ($open.Command -ne "Open" -or $open.Open.Path -ne "source.cpp" -or $open.Open.Line -ne 20)
		{
			throw "Unexpected source navigation message."
		}

		if ($CloseWindow)
		{
			# WM_CLOSE must finish even while the pipe reader is blocked.
			if (![WonderLeakVS.EmbeddedWindow]::RequestClose($handle))
			{
				throw "Failed to close hosted window."
			}
		}
		else { $outgoing.Disconnect() }
		while (!$child.HasExited -and [DateTime]::UtcNow -lt $deadline)
		{
			[Windows.Forms.Application]::DoEvents()
			Start-Sleep -Milliseconds 10
		}
		Assert-GuiExit $child
	}
	finally
	{
		if ($child -and !$child.HasExited) { $child.Kill() }
		$outgoing.Dispose()
		$incoming.Dispose()
		$panel.Dispose()
		[void][GuiTestWindow]::SetThreadDpiAwarenessContext($previousDpi)
	}
	Write-Host "Embedded GUI ($hostName) passed window, resize, theme, concurrent logging, navigation and shutdown checks (WM_CLOSE = $CloseWindow)."
}

& (Join-Path $PSScriptRoot "Test-Vsix.ps1") -Path (Join-Path $output "WonderLeakVS.vsix")
Test-HostCancellation
Test-EmbeddedGui "17.0" "vs2022" $false
Test-EmbeddedGui "18.0" "vs2026" $true
[IO.File]::WriteAllText("$work\source.cpp", ("// Source line`n" * 19) + "int selected_line = 20; // café Ω`n")
$fixtures = Get-ChildItem "$repository\test\TestSession\sessions" -Filter *.wdls
if (!$fixtures) { throw "No GUI session fixtures." }
$dark = $true
foreach ($fixture in $fixtures)
{
	Write-Host "Testing GUI with $($fixture.Name)"
	$copy = Join-Path $work $fixture.Name
	Copy-Item -LiteralPath $fixture.FullName -Destination $copy -Force
	$child = Start-TestGui @("--session", """$copy""") $dark
	Assert-GuiExit $child
	$saved = Get-Content -LiteralPath $settings -Raw | ConvertFrom-Json
	if ($saved.UI.Theme.Dark -eq $dark -or $saved.UI.RecentSessionFile -notcontains $copy)
	{
		throw "The GUI did not save its theme switch and fixture history in the test profile."
	}
	if ((Get-FileHash $copy).Hash -ne (Get-FileHash $fixture.FullName).Hash)
	{
		throw "Opening the session changed the test copy."
	}
	$dark = !$dark
}

# Separate files from the same target exercise concurrent loads and duplicate
# tab titles. Completion order depends on scheduling.
Write-Host "Testing concurrent session loads"
$paths = foreach ($index in 1..3)
{
	$copy = Join-Path $work "concurrent-$index.wdls"
	Copy-Item -LiteralPath "$repository\test\TestSession\sessions\WonderLeak_1_4_0_x64.wdls" -Destination $copy -Force
	$copy
}
$options = foreach ($path in $paths) { "--session"; """$path""" }
$child = Start-TestGui $options
Assert-GuiExit $child
$saved = Get-Content -LiteralPath $settings -Raw | ConvertFrom-Json
foreach ($path in $paths)
{
	if ($saved.UI.RecentSessionFile -notcontains $path) { throw "Missing concurrently loaded session $path" }
}
# The isolated profile starts without Symbols. Loading the sessions can
# initialize the same keys from several threads.
foreach ($key in "ExternalModulePaths", "IgnoreFunctions", "QuerySourceFiles")
{
	if ($null -eq $saved.Symbols.PSObject.Properties[$key]) { throw "Missing symbol preference $key" }
}

$targets = @("TestWinHeap32.exe")
if ($Platform -eq "x64") { $targets += "TestWinHeap64.exe" }
foreach ($name in $targets)
{
	$target = Get-Item -LiteralPath (Join-Path $output $name)
	Write-Host "Testing live GUI with $($target.Name)"
	$child = Start-TestGui @("--current-dir", """$output""", "--", """$($target.FullName)""", "/testcase", "1", "/gui_wait")
	Assert-GuiExit $child
}
Write-Host "GUI regression checks passed ($Platform $Configuration)."
