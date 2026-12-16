#Requires -Version 7.2
[CmdletBinding()]
param(
	[ValidateSet("x86", "x64")]
	[string]$Platform = "x64",
	[ValidateSet("Debug", "Release")]
	[string]$Configuration = "Debug",
	[switch]$IncludeRadTests,
	[string]$DebuggingToolsRoot
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
if (!$DebuggingToolsRoot)
{
	$verifiedRoot = Join-Path $repository "build\_release-dependencies"
	$verifiedDbgHelp = Join-Path $verifiedRoot "$Platform\dbghelp.dll"
	$DebuggingToolsRoot =
		if (Test-Path -LiteralPath $verifiedDbgHelp -PathType Leaf)
		{
			$verifiedRoot
		}
		else
		{
			Join-Path `
				-Path ([Environment]::GetFolderPath("ProgramFilesX86")) `
				-ChildPath "Windows Kits\10\Debuggers"
		}
}

& (Join-Path $PSScriptRoot "Stage-DebuggingTools.ps1") `
	-Platform $Platform `
	-Configuration $Configuration `
	-SourceRoot $DebuggingToolsRoot

$outputDirectory = Join-Path $repository "build\$Platform\$Configuration"
$testExecutable = Join-Path $outputDirectory "WonderLeakTests.exe"
if (!(Test-Path -LiteralPath $testExecutable -PathType Leaf))
{
	throw "Test executable was not built: $testExecutable"
}

$testArguments = @(
	"/out_dir",
	($outputDirectory.TrimEnd("\") + "\"),
	"/solution_dir",
	($repository.TrimEnd("\") + "\")
)
if (!$IncludeRadTests)
{
	$testArguments += "/skip_optional_rad"
}

& $testExecutable @testArguments
if ($LASTEXITCODE -ne 0)
{
	throw "WonderLeak test suite failed with exit code $LASTEXITCODE."
}

& (Join-Path $PSScriptRoot "Test-Runner.ps1") -Platform $Platform -Configuration $Configuration
& (Join-Path $PSScriptRoot "Test-Cli.ps1") -Platform $Platform -Configuration $Configuration
& (Join-Path $PSScriptRoot "Test-StartupSmoke.ps1") `
	-Platform $Platform `
	-Configuration $Configuration
& (Join-Path $PSScriptRoot "Test-Gui.ps1") -Platform $Platform -Configuration $Configuration
& (Join-Path $PSScriptRoot "Test-BinaryMitigations.ps1") `
	-Platform $Platform `
	-Configuration $Configuration
