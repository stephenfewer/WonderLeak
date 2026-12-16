#Requires -Version 7.2
[CmdletBinding()]
param(
	[ValidateSet("x86", "x64")]
	[string]$Platform = "x64",
	[ValidateSet("Debug", "Release")]
	[string]$Configuration = "Release",
	[switch]$IncludeRadTests,
	[string]$RadStudioVersion,
	[switch]$SkipRestore,
	[switch]$SkipTests,
	[switch]$Rebuild,
	[string]$DebuggingToolsRoot,
	[ValidatePattern('^[D-Zd-z]$')]
	[string]$DriveLetter = "R"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$drive = $DriveLetter.ToUpperInvariant() + ":"
if (Test-Path -LiteralPath ($drive + "\"))
{
	throw "The reproducible-build drive '$drive' is already in use."
}

$previousTemp = $env:TEMP
$previousTmp = $env:TMP
$previousNugetPackages = $env:NUGET_PACKAGES
try
{
	& subst.exe $drive $repository
	if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath ($drive + "\")))
	{
		throw "Unable to map '$drive' to the repository."
	}

	$mappedRepository = $drive + "\"
	$temporaryDirectory = Join-Path `
		$mappedRepository `
		"build\_build\release-temp\$Platform-$Configuration"
	New-Item -ItemType Directory -Path $temporaryDirectory -Force | Out-Null
	$env:TEMP = $temporaryDirectory
	$env:TMP = $temporaryDirectory
	$env:NUGET_PACKAGES = Join-Path `
		$mappedRepository `
		"build\_build\nuget-packages"

	$arguments = @{
		Platform = $Platform
		Configuration = $Configuration
		CanonicalSourceRoot = "C:\src\WonderLeak"
	}
	foreach ($name in @(
		"IncludeRadTests",
		"SkipRestore",
		"SkipTests",
		"Rebuild"
	))
	{
		if ((Get-Variable -Name $name -ValueOnly))
		{
			$arguments[$name] = $true
		}
	}
	if ($RadStudioVersion)
	{
		$arguments.RadStudioVersion = $RadStudioVersion
	}
	if ($DebuggingToolsRoot)
	{
		$arguments.DebuggingToolsRoot = $DebuggingToolsRoot
	}

	& (Join-Path $mappedRepository "tools\Invoke-Build.ps1") @arguments
	if ($LASTEXITCODE -ne 0)
	{
		throw "Reproducible build failed with exit code $LASTEXITCODE."
	}
}
finally
{
	$env:TEMP = $previousTemp
	$env:TMP = $previousTmp
	$env:NUGET_PACKAGES = $previousNugetPackages
	if (Test-Path -LiteralPath ($drive + "\"))
	{
		& subst.exe $drive /D
	}
}
