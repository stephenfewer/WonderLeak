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
$work = Join-Path $repository "build\_build\CliChecks\$Platform\$Configuration"
New-Item $work -ItemType Directory -Force | Out-Null
$settings = Join-Path $work "settings.json"
$targetSettings = Join-Path $work "target settings.json"
$session = Join-Path $work "test session.wdls"
@{ Symbols = @{ PDB = @{ UseNTSymbolPath = $false; CustomNTSymbolPath = $output } } } |
	ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $settings
'{}' | Set-Content -LiteralPath $targetSettings
$originalHash = (Get-FileHash -LiteralPath $targetSettings).Hash

function Assert-Cli([int]$Expected, [string[]]$Options, [string]$ExpectedText = "")
{
	$info = [Diagnostics.ProcessStartInfo]::new((Join-Path $output "WonderLeakCLI.exe"))
	$info.UseShellExecute = $false
	$info.CreateNoWindow = $true
	$info.WorkingDirectory = $work
	$info.Environment["wonderleak_test_first"] = "old"
	$info.Environment["TEST_SECOND"] = "preserved"
	$info.RedirectStandardError = $true
	$info.StandardErrorEncoding = [Text.Encoding]::Unicode
	$info.RedirectStandardOutput = $true
	$info.StandardOutputEncoding = [Text.Encoding]::Unicode
	foreach ($argument in @("--settings", "settings.json", "--session", $session) + $Options)
	{
		$info.ArgumentList.Add($argument)
	}
	$process = [Diagnostics.Process]::Start($info)
	try
	{
		$errors = $process.StandardError.ReadToEndAsync()
		$stdout = $process.StandardOutput.ReadToEndAsync()
		if (!$process.WaitForExit(60000))
		{
			$process.Kill($true)
			throw "CLI timed out on $Options"
		}
		if ($process.ExitCode -ne $Expected)
		{
			throw "CLI returned $($process.ExitCode), expected $Expected for $Options. $($errors.GetAwaiter().GetResult())"
		}
		$text = $stdout.GetAwaiter().GetResult()
		if ($ExpectedText -and !$text.Contains($ExpectedText))
		{
			throw "Missing '$ExpectedText' for $Options. $text"
		}
		if ($Options -contains "-Q" -and !$ExpectedText -and $text.Length)
		{
			throw "Unexpected output for quiet query $Options. $text"
		}
	}
	finally
	{
		$process.Dispose()
	}
}

Assert-Cli 0 @("--help") '-E "PROFILING=1;FOO=BAR" --'

$targets = @("TestAPI32.exe")
if ($Platform -eq "x64") { $targets += "TestAPI64.exe" }
foreach ($name in $targets)
{
	# Preclude a stale success if the profiler exits without saving.
	[IO.File]::WriteAllText($session, "")
	Assert-Cli 0 @(
		"--profile-user-types", "true", "--profile-disable-all", "--profile", "--target-exitcode",
		"-E", "WONDERLEAK_TEST_FIRST=one", "-E", "WONDERLEAK_TEST_SECOND=two",
		"--", (Join-Path $output $name), "/name", "API_TestSnapshot",
		"/check_cli", 'directory with spaces\', 'quoted \"text"', "", "--help", "--query",
		"--settings", $targetSettings
	)
	if ((Get-FileHash -LiteralPath $targetSettings).Hash -ne $originalHash)
	{
		throw "The profiler modified the target's settings."
	}
	Assert-Cli 3 @("-Q", "--list-snapshots")
	Assert-Cli 3 @("-Q", "--list-snapshots", "-v") "Name: Snapshot 2"
	Assert-Cli 1 @("-Q", "--list-allocations", "Snapshot 1", "--filter-none")
	Assert-Cli 2 @("-Q", "--list-allocations", "1", "2", "--filter-none")
	Assert-Cli 1 @("-Q", "--list-allocations", "1", "2", "--filter-none", "--text-include", "Allocation Hint: added", "-v") "0x41414141"
	Assert-Cli 0 @("-Q", "--list-allocations", "1", "2", "--filter-none", "--text-include", "Allocation Hint: removed", "--text-exclude", "0x42424242")
	Assert-Cli 1 @("-Q", "--filter-none", "--list-allocations", "1", "2", "--list-allocations", "1")
	Assert-Cli 1 @("-Q", "--list-allocations", "1", "--filter-none", "--text-include", "0x42424242")
	Assert-Cli 1 @("-Q", "--list-allocations", "Snapshot 2", "--filter-none", "--text-include", "0x41414141")
	Assert-Cli 0 @("-Q", "--list-allocations", "2", "--filter-none", "--text-include", "--help")
	Assert-Cli -1 @("-Q", "--list-allocations", "1 bad name")

	foreach ($depth in 0, 1)
	{
		Assert-Cli 0 @(
			"-P", "-X", "-C", "$depth", "--profile-disable-all", "--profile-user-types", "true",
			"--", (Join-Path $output $name), "/name", "API_TestSnapshot"
		)
		Assert-Cli 1 @("-Q", "--list-allocations", "1", "--filter-none")
		Assert-Cli $depth @("-Q", "--list-allocations", "1", "--filter-none", "--text-include", "Call Stack:")
		if ($depth -eq 0)
		{
			# With no stacks every allocation lacks source, so the default nosource rule is disabled.
			Assert-Cli 1 @("-Q", "--list-allocations", "1")
			Assert-Cli 2 @("-Q", "--list-allocations", "Snapshot 1", "Snapshot 2", "--filter-default")
		}
	}
}
foreach ($literal in "--", "--host", "--settings")
{
	# A filter value that resembles a switch must not hide a later settings file.
	'{}' | Set-Content -LiteralPath $targetSettings
	Assert-Cli 0 @("-Q", "--list-allocations", "1", "--filter-none", "--text-include", $literal, "--settings", $targetSettings)
	if ((Get-FileHash -LiteralPath $targetSettings).Hash -eq $originalHash)
	{
		throw "The CLI ignored --settings after --text-include $literal."
	}
}
Assert-Cli -1 @("-P", "-C", "1bad", "--", (Join-Path $output "TestAPI32.exe"), "/count")
Assert-Cli -1 @("-P", "--", $targetSettings)
Write-Host "CLI profiling and query checks passed ($Platform $Configuration)."
