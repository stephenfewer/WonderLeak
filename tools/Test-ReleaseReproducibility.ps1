[CmdletBinding()]
param(
	[Parameter(Mandatory)][string]$ReferenceRoot,
	[Parameter(Mandatory)][string]$CandidateRoot,
	[Parameter(Mandatory)]
	[ValidateSet("x86", "x64")]
	[string]$Architecture,
	[string]$Version = "1.5.0",
	[string]$ExpectedCommit
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$reference = (Resolve-Path -LiteralPath $ReferenceRoot).Path
$candidate = (Resolve-Path -LiteralPath $CandidateRoot).Path
if (!$ExpectedCommit)
{
	$ExpectedCommit = (& git -C $repository rev-parse HEAD).Trim()
}
if ($ExpectedCommit -notmatch "^[0-9a-f]{40}$")
{
	throw "ExpectedCommit must be a complete Git object ID."
}

foreach ($root in @($reference, $candidate))
{
	& (Join-Path $PSScriptRoot "Test-ReleasePackage.ps1") `
		-PackageRoot $root `
		-Architecture $Architecture `
		-Version $Version `
		-ExpectedCommit $ExpectedCommit
}

$portableName = "WonderLeak-$Version-$Architecture-portable.zip"
$installerName = "WonderLeak-$Version-$Architecture-setup.exe"
$symbolsName = "WonderLeak-$Version-$Architecture-symbols.zip"
$checksumsName = "WonderLeak-$Version-$Architecture-SHA256SUMS.txt"
$provenanceName = "WonderLeak-$Version-$Architecture.provenance.json"
$sbomName = "WonderLeak-$Version-$Architecture.spdx.json"
$reproducibleNames = @(
	$portableName,
	$installerName,
	$sbomName
)
if ($Architecture -eq "x64")
{
	$reproducibleNames += @(
		"WonderLeak-$Version-RELEASE_NOTES.md",
		"WonderLeak-$Version.vsix"
	)
}
$layoutDependentNames = @(
	$symbolsName,
	$checksumsName,
	$provenanceName
)
$expectedNames = @(
	$reproducibleNames + $layoutDependentNames |
		Sort-Object
)

function Get-RootNames
{
	param([Parameter(Mandatory)][string]$Root)

	return @(
		Get-ChildItem -LiteralPath $Root -File |
			Select-Object -ExpandProperty Name |
			Sort-Object
	)
}

function Assert-EqualSequence
{
	param(
		[Parameter(Mandatory)][AllowEmptyCollection()][string[]]$Reference,
		[Parameter(Mandatory)][AllowEmptyCollection()][string[]]$Candidate,
		[Parameter(Mandatory)][string]$Description
	)

	if (($Reference -join "`n") -cne ($Candidate -join "`n"))
	{
		throw (
			"$Description differs.`nReference:`n$($Reference -join "`n")" +
			"`nCandidate:`n$($Candidate -join "`n")"
		)
	}
}

Assert-EqualSequence `
	-Reference $expectedNames `
	-Candidate (Get-RootNames -Root $reference) `
	-Description "Reference package file set"
Assert-EqualSequence `
	-Reference $expectedNames `
	-Candidate (Get-RootNames -Root $candidate) `
	-Description "Candidate package file set"

foreach ($name in $reproducibleNames)
{
	$referenceHash = (
		Get-FileHash -LiteralPath (Join-Path $reference $name) -Algorithm SHA256
	).Hash
	$candidateHash = (
		Get-FileHash -LiteralPath (Join-Path $candidate $name) -Algorithm SHA256
	).Hash
	if ($referenceHash -cne $candidateHash)
	{
		throw (
			"Reproducible release asset '$name' differs: " +
			"$referenceHash versus $candidateHash."
		)
	}
}

function Get-ChecksumMap
{
	param(
		[Parameter(Mandatory)][string]$Root,
		[Parameter(Mandatory)][string]$Name
	)

	$map = @{}
	foreach ($line in Get-Content -LiteralPath (Join-Path $Root $Name))
	{
		if ($line -notmatch "^([0-9a-f]{64}) \*(.+)$")
		{
			throw "Invalid checksum line in '$Root': '$line'."
		}
		$entryName = $Matches[2]
		if ($map.ContainsKey($entryName))
		{
			throw "Duplicate checksum entry '$entryName' in '$Root'."
		}
		$map[$entryName] = $Matches[1]
	}
	return $map
}

$referenceChecksums = Get-ChecksumMap `
	-Root $reference `
	-Name $checksumsName
$candidateChecksums = Get-ChecksumMap `
	-Root $candidate `
	-Name $checksumsName
Assert-EqualSequence `
	-Reference @($referenceChecksums.Keys | Sort-Object) `
	-Candidate @($candidateChecksums.Keys | Sort-Object) `
	-Description "Checksum entry set"
foreach ($name in $referenceChecksums.Keys)
{
	if ($name -in @($symbolsName, $provenanceName))
	{
		continue
	}
	if ($referenceChecksums[$name] -cne $candidateChecksums[$name])
	{
		throw "Checksum for reproducible asset '$name' differs."
	}
}

function Get-NormalizedProvenance
{
	param(
		[Parameter(Mandatory)][string]$Root,
		[Parameter(Mandatory)][string]$Name,
		[Parameter(Mandatory)][string]$SymbolsName
	)

	$provenance = Get-Content `
		-LiteralPath (Join-Path $Root $Name) `
		-Raw |
		ConvertFrom-Json
	$symbols = @(
		$provenance.assets |
			Where-Object name -CEQ $SymbolsName
	)
	if ($symbols.Count -ne 1)
	{
		throw "Provenance in '$Root' has no unique symbols asset."
	}
	$symbols[0].size = 0
	$symbols[0].sha256 = "<msvc-pdb-stream-layout>"
	return $provenance | ConvertTo-Json -Depth 100 -Compress
}

$referenceProvenance = Get-NormalizedProvenance `
	-Root $reference `
	-Name $provenanceName `
	-SymbolsName $symbolsName
$candidateProvenance = Get-NormalizedProvenance `
	-Root $candidate `
	-Name $provenanceName `
	-SymbolsName $symbolsName
if ($referenceProvenance -cne $candidateProvenance)
{
	throw "Provenance differs beyond the symbols archive size and hash."
}

function Get-ArchiveEntries
{
	param([Parameter(Mandatory)][string]$Path)

	Add-Type -AssemblyName System.IO.Compression
	$archive = [IO.Compression.ZipFile]::OpenRead($Path)
	try
	{
		return @(
			$archive.Entries |
				Where-Object { !$_.FullName.EndsWith("/") } |
				ForEach-Object {
					"{0}`t{1}" -f $_.FullName, $_.Length
				} |
				Sort-Object
		)
	}
	finally
	{
		$archive.Dispose()
	}
}

Assert-EqualSequence `
	-Reference (Get-ArchiveEntries -Path (
		Join-Path $reference $symbolsName
	)) `
	-Candidate (Get-ArchiveEntries -Path (
		Join-Path $candidate $symbolsName
	)) `
	-Description "Symbols archive entry names and uncompressed sizes"

Write-Host (
	"Release reproducibility gate passed for WonderLeak $Version " +
	"${Architecture}: $($reproducibleNames.Count) assets are byte-identical; " +
	"variation is confined to MSVC full-PDB stream layout and the two " +
	"metadata files derived from its archive hash."
)
