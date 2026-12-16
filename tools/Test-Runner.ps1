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
$PSNativeCommandUseErrorActionPreference = $false
$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$output = Join-Path $repository "build\$Platform\$Configuration"
$bits = if ($Platform -eq "x64") { 64 } else { 32 }

function Assert-TestExit([string]$Executable, [int]$Expected, [string[]]$Options)
{
	$messages = & $Executable @Options 2>&1
	if ($LASTEXITCODE -ne $Expected)
	{
		throw "$Executable returned $LASTEXITCODE, expected $Expected for $Options. $messages"
	}
}

$native = Join-Path $output "TestWinHeap$bits.exe"
foreach ($fixture in $native, (Join-Path $output "TestRust$bits.exe"), (Join-Path $output "TestDotNet$bits.exe"))
{
	& $fixture /count
	$count = $LASTEXITCODE
	if ($count -le 0) { throw "Invalid fixture count from $fixture." }
	Assert-TestExit $fixture -1 @("/testcase", ($count + 1))
	Assert-TestExit $fixture -1 @("/testcase", "1bad")
	Assert-TestExit $fixture -1 @("/testcase", "0")
	Assert-TestExit $fixture -1 @("/testcase")
}
Assert-TestExit $native 0 @("/name", "WinHeap_MallocFree", "/repeat", "2")
Assert-TestExit $native -1 @("/name", "UnknownCase")
Assert-TestExit $native -1 @("/name")
Assert-TestExit $native -1 @("/repeat", "1bad")
Assert-TestExit $native -1 @("/repeat", "99999999999999999")
Assert-TestExit $native -1 @("/noassert", "/export", "UnknownExport")

# Exercise discovery without profiling. The real Rust fixture has one direct case.
$runner = Join-Path $output "WonderLeakTests.exe"
$work = Join-Path $repository "build\_build\RunnerChecks\$Platform\$Configuration"
$arguments = @("/solution_dir", ".", "/out_dir", ".", "/skip_optional_rad")
New-Item (Join-Path $work "test") -ItemType Directory -Force | Out-Null
Push-Location -LiteralPath $work
try
{
	foreach ($project in "TestBCB", "TestDelphi", "TestIPC")
	{
		New-Item "test\$project" -ItemType Directory -Force | Out-Null
		Set-Content -LiteralPath "test\$project\test.cpp" -Value "// No profiling annotations"
	}
	# Stale RAD binaries must never run when skipped.
	foreach ($project in "TestBCB", "TestDelphi")
	{
		Set-Content -LiteralPath "$project.$bits.exe" -Value "Invalid executable"
	}
	Copy-Item -LiteralPath (Join-Path $output "TestRust$bits.exe") -Destination "TestIPC$bits.exe" -Force
	if ($bits -eq 64)
	{
		Remove-Item -LiteralPath "TestIPC32.exe" -ErrorAction SilentlyContinue
		Assert-TestExit $runner -1 $arguments
		Copy-Item -LiteralPath "TestIPC64.exe" -Destination "TestIPC32.exe" -Force
	}
	Assert-TestExit $runner -1 ($arguments + "/include")
	Assert-TestExit $runner 0 $arguments
}
finally
{
	Pop-Location
}
