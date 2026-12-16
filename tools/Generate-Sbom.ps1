[CmdletBinding()]
param(
	[Parameter(Mandatory)][string]$Version,
	[Parameter(Mandatory)][ValidateSet('x86', 'x64')][string]$Architecture,
	[Parameter(Mandatory)][string]$OutputPath,
	[string]$ManifestPath = (Join-Path $PSScriptRoot '..\DEPENDENCIES.json')
)

$ErrorActionPreference = 'Stop'

function Get-SpdxId
{
	param([Parameter(Mandatory)][string]$Value)

	return 'SPDXRef-' + ($Value -replace '[^A-Za-z0-9.-]', '-')
}

$repositoryRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$manifest = Get-Content -LiteralPath (Resolve-Path -LiteralPath $ManifestPath) -Raw |
	ConvertFrom-Json

$commit = (& git -C $repositoryRoot rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0)
{
	throw 'Unable to identify the source commit for the SBOM.'
}
$commitTime = [DateTimeOffset]::FromUnixTimeSeconds(
	[int64](& git -C $repositoryRoot show -s --format=%ct HEAD)
).UtcDateTime.ToString('yyyy-MM-ddTHH:mm:ssZ', [cultureinfo]::InvariantCulture)

$documentName = "WonderLeak-$Version-$Architecture"
$rootPackageId = Get-SpdxId 'WonderLeak'
$packages = @(
	[ordered]@{
		SPDXID = $rootPackageId
		name = 'WonderLeak'
		versionInfo = $Version
		downloadLocation = 'https://github.com/stephenfewer/WonderLeak'
		filesAnalyzed = $false
		licenseConcluded = 'MIT'
		licenseDeclared = 'MIT'
		copyrightText = 'Copyright 2026 Stephen Fewer'
		externalRefs = @(
			[ordered]@{
				referenceCategory = 'PACKAGE-MANAGER'
				referenceType = 'purl'
				referenceLocator = "pkg:github/stephenfewer/WonderLeak@$commit"
			}
		)
	}
)
$relationships = @(
	[ordered]@{
		spdxElementId = 'SPDXRef-DOCUMENT'
		relationshipType = 'DESCRIBES'
		relatedSpdxElement = $rootPackageId
	}
)

foreach ($dependency in $manifest.dependencies | Where-Object ships)
{
	$packageId = Get-SpdxId $dependency.id
	$package = [ordered]@{
		SPDXID = $packageId
		name = $dependency.name
		versionInfo = $dependency.version
		downloadLocation = $dependency.upstream
		filesAnalyzed = $false
		licenseConcluded = $dependency.license
		licenseDeclared = $dependency.license
		copyrightText = 'NOASSERTION'
		externalRefs = @(
			[ordered]@{
				referenceCategory = 'PACKAGE-MANAGER'
				referenceType = 'purl'
				referenceLocator = $dependency.purl
			}
		)
	}
	$contentSha256Property =
		$dependency.PSObject.Properties['contentSha256']
	if ($null -ne $contentSha256Property -and
		$contentSha256Property.Value)
	{
		$package.checksums = @(
			[ordered]@{
				algorithm = 'SHA256'
				checksumValue = $contentSha256Property.Value
			}
		)
	}
	$packages += $package
	$relationships += [ordered]@{
		spdxElementId = $rootPackageId
		relationshipType = 'DEPENDS_ON'
		relatedSpdxElement = $packageId
	}
}

# These are the short license references supplied with the pinned inputs in
# release/dependencies.json. Keep the vendor terms and redistribution links
# distinct from the first-party MIT license.
$inputs = Get-Content -Raw -LiteralPath (
	Join-Path $repositoryRoot 'release/dependencies.json'
) | ConvertFrom-Json
$licenses = @(
	[ordered]@{
		licenseId = 'LicenseRef-Microsoft-Visual-Cpp-Redistributable'
		name = 'Microsoft Visual C++ Redistributable'
		extractedText = $inputs.visualCppRedistributable.license
		seeAlsos = @(
			$inputs.visualCppRedistributable.source
			'https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files?view=msvc-170'
		)
		comment = 'Short license reference from release/dependencies.json, visualCppRedistributable.license.'
	}
	[ordered]@{
		licenseId = 'LicenseRef-Microsoft-Windows-SDK'
		name = 'Microsoft Windows SDK'
		extractedText = $inputs.debuggingTools.license
		seeAlsos = @($inputs.debuggingTools.redistList, $inputs.debuggingTools.source)
		comment = 'Short license reference from release/dependencies.json, debuggingTools.license.'
	}
)

$sbom = [ordered]@{
	spdxVersion = 'SPDX-2.3'
	dataLicense = 'CC0-1.0'
	SPDXID = 'SPDXRef-DOCUMENT'
	name = $documentName
	documentNamespace = "https://github.com/stephenfewer/WonderLeak/sbom/$commit/$Version/$Architecture"
	creationInfo = [ordered]@{
		created = $commitTime
		creators = @('Tool: WonderLeak tools/Generate-Sbom.ps1')
		licenseListVersion = '3.27'
	}
	documentDescribes = @($rootPackageId)
	hasExtractedLicensingInfos = $licenses
	packages = $packages
	relationships = $relationships
}

$OutputPath = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($OutputPath)
$parentDirectory = Split-Path -Parent $OutputPath
if ($parentDirectory)
{
	New-Item -ItemType Directory -Path $parentDirectory -Force | Out-Null
}
$json = $sbom | ConvertTo-Json -Depth 12
[IO.File]::WriteAllText(
	$OutputPath,
	$json + "`n",
	[Text.UTF8Encoding]::new($false)
)
& (Join-Path $PSScriptRoot 'Test-Sbom.ps1') `
	-Path $OutputPath -Architecture $Architecture -Version $Version `
	-ExpectedCommit $commit -ManifestPath $ManifestPath
