#Requires -Version 7.2
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string]$Path,
	[Parameter(Mandatory)][ValidateSet("x86", "x64")][string]$Architecture,
	[Parameter(Mandatory)][string]$Version,
	[Parameter(Mandatory)][string]$ExpectedCommit,
	[string]$ManifestPath = (Join-Path $PSScriptRoot "..\DEPENDENCIES.json")
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$sbom = Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json
$manifest = Get-Content -LiteralPath $ManifestPath -Raw | ConvertFrom-Json
$shipping = @($manifest.dependencies | Where-Object ships)
$namespace = "https://github.com/stephenfewer/WonderLeak/sbom/$ExpectedCommit/$Version/$Architecture"
if ($sbom.spdxVersion -cne "SPDX-2.3" -or $sbom.dataLicense -cne "CC0-1.0" -or
	$sbom.name -cne "WonderLeak-$Version-$Architecture" -or
	$sbom.documentNamespace -cne $namespace -or
	$sbom.packages.Count -ne ($shipping.Count + 1))
{
	throw "Unexpected SPDX document metadata or package count."
}

$ids = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$references = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($package in $sbom.packages)
{
	if (!$ids.Add($package.SPDXID))
	{
		throw "Duplicate SPDX package ID: $($package.SPDXID)"
	}
	foreach ($expression in @($package.licenseDeclared, $package.licenseConcluded))
	{
		foreach ($match in [regex]::Matches($expression, 'LicenseRef-[A-Za-z0-9.\-]+'))
		{
			[void]$references.Add($match.Value)
		}
	}
}
foreach ($info in $sbom.hasExtractedLicensingInfos)
{
	if ([string]::IsNullOrWhiteSpace($info.extractedText) -or
		!$references.Remove($info.licenseId))
	{
		throw "Empty, duplicated or unused license definition: $($info.licenseId)"
	}
}
if ($references.Count)
{
	throw "Undefined SPDX license references: $($references -join ', ')"
}

$root = @($sbom.packages | Where-Object SPDXID -CEQ "SPDXRef-WonderLeak")
if ($root.Count -ne 1 -or $root[0].versionInfo -cne $Version -or
	$root[0].licenseDeclared -cne "MIT" -or $root[0].licenseConcluded -cne "MIT" -or
	$root[0].externalRefs.referenceLocator -cnotcontains "pkg:github/stephenfewer/WonderLeak@$ExpectedCommit")
{
	throw "Release SBOM does not describe the expected WonderLeak build."
}
$linked = @($sbom.relationships | Where-Object {
	$_.spdxElementId -ceq "SPDXRef-WonderLeak" -and $_.relationshipType -ceq "DEPENDS_ON"
} | ForEach-Object relatedSpdxElement)
foreach ($dependency in $shipping)
{
	$id = "SPDXRef-" + ($dependency.id -replace '[^A-Za-z0-9.-]', '-')
	$entry = @($sbom.packages | Where-Object SPDXID -CEQ $id)
	if ($entry.Count -ne 1 -or $linked -cnotcontains $id -or
		$entry[0].versionInfo -cne $dependency.version -or
		$entry[0].externalRefs.referenceLocator -cnotcontains $dependency.purl -or
		$entry[0].licenseDeclared -cne $dependency.license -or
		$entry[0].licenseConcluded -cne $dependency.license)
	{
		throw "SBOM inventory mismatch for $id."
	}
}
Write-Host "Validated $Architecture SPDX 2.3 inventory and license references for $($sbom.packages.Count) packages."
