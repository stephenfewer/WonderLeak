[CmdletBinding()]
param(
	[Parameter(Mandatory)][string]$PackageRoot,
	[Parameter(Mandatory)]
	[ValidateSet("x86", "x64")]
	[string]$Architecture,
	[string]$Version = "1.5.0",
	[string]$ExpectedCommit,
	[switch]$AllowDirtyProvenance
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "ReleaseChecks.ps1")

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$root = (Resolve-Path -LiteralPath $PackageRoot).Path
$prefix = "WonderLeak-$Version-$Architecture"
$required = @(
	"$prefix-setup.exe"
	"$prefix-portable.zip"
	"$prefix-symbols.zip"
	"$prefix.provenance.json"
	"$prefix.spdx.json"
	"$prefix-SHA256SUMS.txt"
)
if ($Architecture -eq "x64")
{
	$required += @("WonderLeak-$Version.vsix", "WonderLeak-$Version-RELEASE_NOTES.md")
}
$entries = @(Get-ChildItem -LiteralPath $root -Force)
if ($entries.Count -ne $required.Count -or
	@($entries | Where-Object { $_.PSIsContainer -or $required -cnotcontains $_.Name }).Count)
{
	throw "Unexpected $Architecture release files. Expected exactly: $($required -join ', ')"
}
$packageManifest = Get-Content `
	-LiteralPath (Join-Path $repository "release\package.json") `
	-Raw |
	ConvertFrom-Json
if (!$ExpectedCommit)
{
	$ExpectedCommit = (& git -C $repository rev-parse HEAD).Trim()
}
if ($ExpectedCommit -notmatch "^[0-9a-f]{40}$")
{
	throw "ExpectedCommit must be a complete Git object ID."
}

& (Join-Path $PSScriptRoot "Test-ReleaseArtifacts.ps1") `
	-ArtifactRoot $root `
	-CanonicalSourceRoot $packageManifest.canonicalSourceRoot `
	-AllowedEmail $packageManifest.approvedArtifactEmails

$portablePath = Join-Path `
	$root `
	"WonderLeak-$Version-$Architecture-portable.zip"
$symbolsPath = Join-Path `
	$root `
	"WonderLeak-$Version-$Architecture-symbols.zip"
$structuredRoot = Join-Path `
	$repository `
	("build\_build\release-package-audit-" +
		[Guid]::NewGuid().ToString("N"))
$portableRoot = Join-Path $structuredRoot "portable"
$symbolsRoot = Join-Path $structuredRoot "symbols"
$pdbAuditRoot = Join-Path $structuredRoot "pdb-audit"
New-Item `
	-ItemType Directory `
	-Path $portableRoot, $symbolsRoot, $pdbAuditRoot `
	-Force |
	Out-Null
Expand-Archive -LiteralPath $portablePath -DestinationPath $portableRoot
Expand-Archive -LiteralPath $symbolsPath -DestinationPath $symbolsRoot

function Copy-UniqueReleaseFile
{
	param(
		[Parameter(Mandatory)][string]$SearchRoot,
		[Parameter(Mandatory)][string]$Name
	)

	$matches = @(
		Get-ChildItem `
			-LiteralPath $SearchRoot `
			-Recurse `
			-Filter $Name `
			-File
	)
	if ($matches.Count -ne 1)
	{
		throw "Expected exactly one '$Name' in '$SearchRoot'."
	}
	Copy-Item `
		-LiteralPath $matches[0].FullName `
		-Destination (Join-Path $pdbAuditRoot $Name)
}

$peNames = @(
	"WonderLeakCLI.exe",
	"WonderLeakGUI.exe",
	"WonderLeakHook32.dll",
	"WonderLeakSymbols.exe"
)
if ($Architecture -eq "x64")
{
	$peNames += "WonderLeakHook64.dll"
}
foreach ($name in $peNames)
{
	Copy-UniqueReleaseFile -SearchRoot $portableRoot -Name $name
}
foreach ($name in @(
	Get-ChildItem -LiteralPath $symbolsRoot -Recurse -Filter "*.pdb" -File |
		Select-Object -ExpandProperty Name
))
{
	Copy-UniqueReleaseFile -SearchRoot $symbolsRoot -Name $name
}

$vsix = @(
	Get-ChildItem `
		-LiteralPath $portableRoot `
		-Recurse `
		-Filter "WonderLeakVS.vsix" `
		-File
)
if ($vsix.Count -ne 1)
{
	throw "Portable archive does not contain exactly one VSIX."
}
& (Join-Path $PSScriptRoot "Test-Vsix.ps1") -Path $vsix[0].FullName
if ($Architecture -eq "x64")
{
	$standalone = Join-Path $root "WonderLeak-$Version.vsix"
	if ((Get-FileHash -LiteralPath $standalone).Hash -cne (Get-FileHash -LiteralPath $vsix[0].FullName).Hash)
	{
		throw "The standalone VSIX differs from the extension in the x64 portable archive."
	}
}
Add-Type -AssemblyName System.IO.Compression
$vsixStream = [IO.File]::OpenRead($vsix[0].FullName)
try
{
	$vsixArchive = [IO.Compression.ZipArchive]::new(
		$vsixStream,
		[IO.Compression.ZipArchiveMode]::Read,
		$false
	)
	try
	{
		$assemblyEntries = @(
			$vsixArchive.Entries |
				Where-Object FullName -eq "WonderLeakVS.dll"
		)
		if ($assemblyEntries.Count -ne 1)
		{
			throw "VSIX does not contain exactly one WonderLeakVS.dll."
		}
		$input = $assemblyEntries[0].Open()
		$output = [IO.File]::Create(
			(Join-Path $pdbAuditRoot "WonderLeakVS.dll")
		)
		try
		{
			$input.CopyTo($output)
		}
		finally
		{
			$output.Dispose()
			$input.Dispose()
		}
	}
	finally
	{
		$vsixArchive.Dispose()
	}
}
finally
{
	$vsixStream.Dispose()
}

& (Join-Path $PSScriptRoot "Test-ReleaseArtifacts.ps1") `
	-ArtifactRoot $pdbAuditRoot `
	-CanonicalSourceRoot $packageManifest.canonicalSourceRoot `
	-AllowedEmail $packageManifest.approvedArtifactEmails `
	-RequirePdb

$checksumFiles = @(
	Get-ChildItem `
		-LiteralPath $root `
		-Filter "WonderLeak-$Version-$Architecture-SHA256SUMS.txt" `
		-File
)
if ($checksumFiles.Count -ne 1)
{
	throw "Expected exactly one architecture checksum file."
}
$declared = [Collections.Generic.Dictionary[string, string]]::new(
	[StringComparer]::Ordinal
)
foreach ($line in Get-Content -LiteralPath $checksumFiles[0].FullName)
{
	if ($line -notmatch "^([0-9a-f]{64}) \*(.+)$")
	{
		throw "Invalid checksum line: '$line'."
	}
	if (!$declared.TryAdd($Matches[2], $Matches[1]))
	{
		throw "Duplicate checksum entry '$($Matches[2])'."
	}
}
$expectedFiles = @(
	Get-ChildItem -LiteralPath $root -File |
		Where-Object FullName -ne $checksumFiles[0].FullName |
		Sort-Object Name
)
if ($declared.Count -ne $expectedFiles.Count)
{
	throw "Checksum manifest does not cover every package file."
}
$verifiedAssets = @{}
foreach ($file in $expectedFiles)
{
	if (!$declared.ContainsKey($file.Name))
	{
		throw "Checksum manifest omits '$($file.Name)'."
	}
	$actual = (
		Get-FileHash -Algorithm SHA256 -LiteralPath $file.FullName
	).Hash.ToLowerInvariant()
	if ($actual -cne $declared[$file.Name])
	{
		throw "Checksum mismatch for '$($file.Name)'."
	}
	if ($file.Name -cne "$prefix.provenance.json")
	{
		$verifiedAssets[$file.Name] = @{ size = $file.Length; sha256 = $actual }
	}
}

$provenancePath = Join-Path `
	$root `
	"WonderLeak-$Version-$Architecture.provenance.json"
$provenance = Get-Content -LiteralPath $provenancePath -Raw |
	ConvertFrom-Json
if ($provenance.schemaVersion -ne 1 -or
	$provenance.source.commit -cne $ExpectedCommit -or
	$provenance.build.architecture -cne $Architecture -or
	$provenance.build.configuration -cne "Release" -or
	$provenance.build.unsigned -ne $true)
{
	throw "Release provenance does not describe the expected unsigned build."
}
if (!$AllowDirtyProvenance -and $provenance.source.dirty -ne $false)
{
	throw "Release provenance identifies a dirty source tree."
}
Assert-ProvenanceAssets -Verified $verifiedAssets -Assets $provenance.assets

$sbomPath = Join-Path `
	$root `
	"WonderLeak-$Version-$Architecture.spdx.json"
& (Join-Path $PSScriptRoot "Test-Sbom.ps1") `
	-Path $sbomPath -Architecture $Architecture -Version $Version `
	-ExpectedCommit $ExpectedCommit

$installer = Get-Item -LiteralPath (
	Join-Path $root "WonderLeak-$Version-$Architecture-setup.exe"
)
$signature = Get-AuthenticodeSignature -LiteralPath $installer.FullName
if ($signature.Status -ne
	[Management.Automation.SignatureStatus]::NotSigned)
{
	throw "Release installer is not explicitly unsigned."
}

Write-Host (
	"Release package gate passed for WonderLeak $Version ${Architecture}: " +
	"$($expectedFiles.Count) checksums, provenance, SPDX, archives, and " +
	"unsigned installer validated."
)
