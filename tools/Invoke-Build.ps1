#Requires -Version 7.2
[CmdletBinding()]
param(
	[ValidateSet("x86", "x64")]
	[string]$Platform = "x64",
	[ValidateSet("Debug", "Release")]
	[string]$Configuration = "Debug",
	[switch]$IncludeRadTests,
	[string]$RadStudioVersion,
	[switch]$SkipRestore,
	[switch]$SkipTests,
	[switch]$Rebuild,
	[string]$DebuggingToolsRoot,
	[long]$BuildTimestampUtc,
	[string]$CanonicalSourceRoot = "C:\src\WonderLeak"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if ($BuildTimestampUtc -eq 0)
{
	$BuildTimestampUtc = [long](
		& git -C $repository show -s --format=%ct HEAD
	)
	if ($LASTEXITCODE -ne 0 -or $BuildTimestampUtc -le 0)
	{
		throw "Unable to derive the build timestamp from the source commit."
	}
}
if ($CanonicalSourceRoot -notmatch
	'^(?:[A-Za-z]:\\|\\\\[^\\]+\\[^\\]+(?:\\|$))')
{
	throw "CanonicalSourceRoot must be an absolute Windows path."
}
$sourceRootForPathMap = $repository.TrimEnd("\")
$vswhereCandidates = @(
	(Join-Path `
		-Path ([Environment]::GetFolderPath("ProgramFilesX86")) `
		-ChildPath "Microsoft Visual Studio\Installer\vswhere.exe"),
	(Join-Path `
		-Path ([Environment]::GetFolderPath("ProgramFiles")) `
		-ChildPath "Microsoft Visual Studio\Installer\vswhere.exe")
)
$vswhere = $vswhereCandidates |
	Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } |
	Select-Object -First 1

$msbuild = $null
if ($vswhere)
{
	$msbuild = @(
		& $vswhere `
			-latest `
			-products "*" `
			-version "[17.0,18.0)" `
			-requires Microsoft.Component.MSBuild `
			-find "MSBuild\**\Bin\MSBuild.exe"
	) | Select-Object -First 1
}
if (!$msbuild)
{
	$command = Get-Command msbuild.exe -ErrorAction SilentlyContinue
	if ($command)
	{
		$msbuild = $command.Source
	}
}
if (!$msbuild)
{
	throw "MSBuild from Visual Studio 2022 was not found."
}

$msbuildVersion = [Version](Get-Item -LiteralPath $msbuild).VersionInfo.FileVersion
if ($msbuildVersion.Major -ne 17 -or $msbuildVersion.Minor -ne 14)
{
	throw "WonderLeak requires the Visual Studio 2022 17.14 toolchain; found " +
		"$msbuildVersion at '$msbuild'."
}

$sdkVersion = "10.0.26100.0"
$sdkInclude = Join-Path `
	-Path ([Environment]::GetFolderPath("ProgramFilesX86")) `
	-ChildPath "Windows Kits\10\Include\$sdkVersion"
if (!(Test-Path -LiteralPath $sdkInclude -PathType Container))
{
	throw "Windows SDK $sdkVersion was not found at '$sdkInclude'."
}

$rustVersionOutput = @(& rustc -Vv)
if ($LASTEXITCODE -ne 0)
{
	throw "The Rust toolchain from rust-toolchain.toml could not be loaded."
}
$rustRelease = (
	$rustVersionOutput |
		Where-Object { $_ -match "^release:\s+(.+)$" } |
		ForEach-Object { $Matches[1] }
)
$rustCommit = (
	$rustVersionOutput |
		Where-Object { $_ -match "^commit-hash:\s+(.+)$" } |
		ForEach-Object { $Matches[1] }
)
if ($rustRelease -ne "1.94.1" -or
	$rustCommit -ne "e408947bfd200af42db322daf0fadfe7e26d3bd1")
{
	throw "Unexpected Rust toolchain: release '$rustRelease', commit '$rustCommit'."
}

Write-Host "MSBuild: $msbuildVersion ($msbuild)"
Write-Host "Windows SDK: $sdkVersion"
Write-Host "Rust: $rustRelease ($rustCommit)"

$commonProperties = @(
	"-property:Platform=$Platform",
	"-property:Configuration=$Configuration",
	"-property:ContinuousIntegrationBuild=true",
	"-property:RestoreLockedMode=true",
	"-property:WonderLeakBuildTimestampUtc=$BuildTimestampUtc",
	"-property:WonderLeakSourceRoot=$sourceRootForPathMap",
	"-property:WonderLeakCanonicalSourceRoot=$CanonicalSourceRoot"
)

if (!$SkipRestore)
{
	& $msbuild `
		(Join-Path $repository "WonderLeak.sln") `
		-noLogo `
		-nodeReuse:false `
		-verbosity:minimal `
		-target:Restore `
		@commonProperties
	if ($LASTEXITCODE -ne 0)
	{
		throw "Dependency restore failed with exit code $LASTEXITCODE."
	}
}

$buildProperties = @($commonProperties)
if ($IncludeRadTests)
{
	if ($RadStudioVersion)
	{
		$buildProperties += "-property:RadStudioVersion=$RadStudioVersion"
	}
}
else
{
	$buildProperties += "-property:SkipTestBCB=true"
	$buildProperties += "-property:SkipTestDelphi=true"
}

if ($Rebuild)
{
	& $msbuild `
		(Join-Path $repository "WonderLeak.sln") `
		-noLogo `
		-nodeReuse:false `
		-verbosity:minimal `
		-maxCpuCount `
		-property:BuildInParallel=true `
		-target:Clean `
		@buildProperties
	if ($LASTEXITCODE -ne 0)
	{
		throw "Solution clean failed with exit code $LASTEXITCODE."
	}
}

& $msbuild `
	(Join-Path $repository "WonderLeak.sln") `
	-noLogo `
	-nodeReuse:false `
	-verbosity:minimal `
	-maxCpuCount `
	-property:BuildInParallel=true `
	-target:Build `
	@buildProperties
if ($LASTEXITCODE -ne 0)
{
	throw "Solution build failed with exit code $LASTEXITCODE."
}

if ($SkipTests)
{
	return
}

# Compile the same GUI sources with test-only input and state checks. Build the
# project directly so the normal solution and release builds stay independent.
$guiPlatform = if ($Platform -eq "x86") { "Win32" } else { "x64" }
$guiTarget = if ($Rebuild) { "Rebuild" } else { "Build" }
$guiProperties = @($commonProperties | Where-Object { $_ -notlike "-property:Platform=*" })
& $msbuild `
	(Join-Path $repository "src\GUI\WonderLeakGUI.vcxproj") `
	-noLogo -nodeReuse:false -verbosity:minimal "-target:$guiTarget" `
	"-property:Platform=$guiPlatform" "-property:SolutionDir=$repository\" `
	-property:WonderLeakGuiTests=true @guiProperties
if ($LASTEXITCODE -ne 0)
{
	throw "GUI test build failed with exit code $LASTEXITCODE."
}

$testArguments = @{
	Platform = $Platform
	Configuration = $Configuration
}
if ($IncludeRadTests)
{
	$testArguments.IncludeRadTests = $true
}
if ($DebuggingToolsRoot)
{
	$testArguments.DebuggingToolsRoot = $DebuggingToolsRoot
}
& (Join-Path $PSScriptRoot "Invoke-Tests.ps1") @testArguments
