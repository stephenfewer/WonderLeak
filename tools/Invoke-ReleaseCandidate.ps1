#Requires -Version 7.2
[CmdletBinding()]
param(
	[ValidateSet("x86", "x64")]
	[string[]]$Architecture = @("x86", "x64"),
	[string]$Version = "1.5.0",
	[string]$OutputRoot = (
		Join-Path $PSScriptRoot "..\build\_release\1.5.0"
	),
	[switch]$SkipBuild,
	[switch]$AllowDirty
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$status = @(& git -C $repository status --porcelain=v1)
if ($LASTEXITCODE -ne 0)
{
	throw "Unable to inspect the source tree."
}
if (!$AllowDirty -and $status.Count -ne 0)
{
	throw "A release candidate must be produced from a clean source tree."
}

& (Join-Path $PSScriptRoot "Acquire-ReleaseDependencies.ps1")
& (Join-Path $PSScriptRoot "Acquire-InnoSetup.ps1")
& (Join-Path $PSScriptRoot "Invoke-Documentation.ps1")

$commit = (& git -C $repository rev-parse HEAD).Trim()
$outputPath = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($OutputRoot)
foreach ($target in $Architecture)
{
	if (!$SkipBuild)
	{
		& (Join-Path $PSScriptRoot "Invoke-ReproducibleBuild.ps1") `
			-Platform $target `
			-Configuration Release `
			-Rebuild
	}

	$output = Join-Path $outputPath $target
	$packageArguments = @{
		Architecture = $target
		Version = $Version
		OutputDirectory = $output
	}
	if ($AllowDirty)
	{
		$packageArguments.AllowDirty = $true
	}
	& (Join-Path $PSScriptRoot "New-ReleasePackage.ps1") @packageArguments

	$gateArguments = @{
		PackageRoot = $output
		Architecture = $target
		Version = $Version
		ExpectedCommit = $commit
	}
	if ($AllowDirty)
	{
		$gateArguments.AllowDirtyProvenance = $true
	}
	& (Join-Path $PSScriptRoot "Test-ReleasePackage.ps1") @gateArguments
}

Write-Host (
	"Release-candidate dry run completed for commit $commit. This command " +
	"has no publication capability."
)
