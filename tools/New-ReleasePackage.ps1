[CmdletBinding()]
param(
	[Parameter(Mandatory)]
	[ValidateSet("x86", "x64")]
	[string]$Architecture,
	[string]$Version = "1.5.0",
	[string]$BuildDirectory,
	[string]$HelpDirectory = (
		Join-Path $PSScriptRoot "..\build\_build\help-html"
	),
	[string]$DependencyRoot = (
		Join-Path $PSScriptRoot "..\build\_release-dependencies"
	),
	[string]$InnoRoot = (
		Join-Path $PSScriptRoot "..\build\_build\inno-setup"
	),
	[string]$OutputDirectory,
	[switch]$AllowDirty,
	[switch]$SkipInstallerTest
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "ReleaseChecks.ps1")

if ($PSVersionTable.PSVersion.Major -lt 7)
{
	throw "Release packaging requires PowerShell 7 or later."
}

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$packageManifestPath = Join-Path $repository "release\package.json"
$packageManifest = Get-Content -LiteralPath $packageManifestPath -Raw |
	ConvertFrom-Json
if ($Version -cne $packageManifest.version)
{
	throw (
		"Package version '$Version' does not match release/package.json " +
		"version '$($packageManifest.version)'."
	)
}
$architectureManifest = $packageManifest.architectures.$Architecture
if ($null -eq $architectureManifest)
{
	throw "No package manifest exists for '$Architecture'."
}

if (!$BuildDirectory)
{
	$BuildDirectory = Join-Path $repository "build\$Architecture\Release"
}
if (!$OutputDirectory)
{
	$OutputDirectory = Join-Path `
		$repository `
		"build\_release\$Version\$Architecture"
}
$buildPath = (Resolve-Path -LiteralPath $BuildDirectory).Path
$helpPath = (Resolve-Path -LiteralPath $HelpDirectory).Path
$dependencyPath = (Resolve-Path -LiteralPath $DependencyRoot).Path
$innoPath = (Resolve-Path -LiteralPath $InnoRoot).Path
$iscc = Join-Path $innoPath "ISCC.exe"
$innoManifest = Get-Content `
	-LiteralPath (Join-Path $repository "release\dependencies.json") `
	-Raw |
	ConvertFrom-Json
Assert-ReleaseInputs -Compiler $iscc -DependencyRoot $dependencyPath `
	-Architecture $Architecture -DebuggingTools $packageManifest.debuggingTools `
	-Manifest $innoManifest
$outputPath = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
if (Test-Path -LiteralPath $outputPath)
{
	$existing = @(Get-ChildItem -LiteralPath $outputPath -Force)
	if ($existing.Count -ne 0)
	{
		throw "Release output directory must be empty: '$outputPath'."
	}
}
New-Item -ItemType Directory -Path $outputPath -Force | Out-Null

$status = @(& git -C $repository status --porcelain=v1)
if ($LASTEXITCODE -ne 0)
{
	throw "Unable to inspect the source tree."
}
if (!$AllowDirty -and $status.Count -ne 0)
{
	throw "Refusing to package a dirty source tree."
}
$commit = (& git -C $repository rev-parse HEAD).Trim()
$commitTimeSeconds = [int64](
	& git -C $repository show -s --format=%ct HEAD
)
if ($LASTEXITCODE -ne 0 -or $commit -notmatch "^[0-9a-f]{40}$" -or
	$commitTimeSeconds -le 0)
{
	throw "Unable to identify the source revision."
}
$commitTime = [DateTimeOffset]::FromUnixTimeSeconds($commitTimeSeconds)
if ($commitTime.Year -lt 1980)
{
	$commitTime = [DateTimeOffset]::new(
		1980,
		1,
		1,
		0,
		0,
		0,
		[TimeSpan]::Zero
	)
}
$stableVsixExtensionSeed = "$($packageManifest.name)/$Version"
$stableVsixExtensionHash = [Security.Cryptography.SHA256]::HashData(
	[Text.Encoding]::UTF8.GetBytes($stableVsixExtensionSeed)
)
$stableVsixExtensionHashText = (
	[Convert]::ToHexString($stableVsixExtensionHash).ToLowerInvariant()
)
$stableVsixExtensionLeaf = $stableVsixExtensionHashText.Substring(0, 8) +
	"." + $stableVsixExtensionHashText.Substring(8, 3)
$stableVsixExtensionDirectoryJson = (
	"[installdir]\Common7\IDE\Extensions\$stableVsixExtensionLeaf" |
	ConvertTo-Json -Compress
)

$workingRoot = Join-Path `
	$repository `
	("build\_build\package-" + $Architecture + "-" +
		[Guid]::NewGuid().ToString("N"))
$applicationStage = Join-Path $workingRoot "application"
$symbolStage = Join-Path `
	$workingRoot `
	"WonderLeak-$Version-$Architecture-symbols"
$auditStage = Join-Path $workingRoot "audit"
New-Item `
	-ItemType Directory `
	-Path $applicationStage, $symbolStage, $auditStage `
	-Force |
	Out-Null

function Copy-RequiredFile
{
	param(
		[Parameter(Mandatory)][string]$Source,
		[Parameter(Mandatory)][string]$Destination
	)

	if (!(Test-Path -LiteralPath $Source -PathType Leaf))
	{
		throw "Required release input is missing: '$Source'."
	}
	$parent = Split-Path -Parent $Destination
	New-Item -ItemType Directory -Path $parent -Force | Out-Null
	Copy-Item -LiteralPath $Source -Destination $Destination -Force
}

function Copy-NormalizedTextFile
{
	param(
		[Parameter(Mandatory)][string]$Source,
		[Parameter(Mandatory)][string]$Destination
	)

	if (!(Test-Path -LiteralPath $Source -PathType Leaf))
	{
		throw "Required release input is missing: '$Source'."
	}
	$parent = Split-Path -Parent $Destination
	New-Item -ItemType Directory -Path $parent -Force | Out-Null
	$text = [IO.File]::ReadAllText($Source)
	$text = $text.Replace("`r`n", "`n").Replace("`r", "`n")
	[IO.File]::WriteAllText(
		$Destination,
		$text,
		[Text.UTF8Encoding]::new($false)
	)
}

function Copy-NormalizedArchive
{
	param(
		[Parameter(Mandatory)][string]$Source,
		[Parameter(Mandatory)][string]$Destination
	)

	Add-Type -AssemblyName System.IO.Compression
	$sourceStream = [IO.File]::OpenRead($Source)
	try
	{
		$sourceArchive = [IO.Compression.ZipArchive]::new(
			$sourceStream,
			[IO.Compression.ZipArchiveMode]::Read,
			$false
		)
		try
		{
			$destinationStream = [IO.File]::Create($Destination)
			try
			{
				$destinationArchive = [IO.Compression.ZipArchive]::new(
					$destinationStream,
					[IO.Compression.ZipArchiveMode]::Create,
					$false
				)
				try
				{
					foreach ($sourceEntry in $sourceArchive.Entries |
						Sort-Object FullName)
					{
						if ($sourceEntry.FullName.EndsWith("/"))
						{
							continue
						}
						$destinationEntry =
							$destinationArchive.CreateEntry(
								$sourceEntry.FullName,
								[IO.Compression.CompressionLevel]::Optimal
							)
						$destinationEntry.LastWriteTime = $commitTime
						$destinationEntry.ExternalAttributes = 0
						$input = $sourceEntry.Open()
						$output = $destinationEntry.Open()
						try
						{
							if ($sourceEntry.FullName -in @(
								"catalog.json",
								"manifest.json"
							))
							{
								$reader = [IO.StreamReader]::new(
									$input,
									[Text.UTF8Encoding]::new($false),
									$true,
									1024,
									$true
								)
								try
								{
									$json = $reader.ReadToEnd()
								}
								finally
								{
									$reader.Dispose()
								}
								$extensionDirectoryPattern =
									'"extensionDir"\s*:\s*"[^"]+"'
								$extensionDirectoryMatches = @(
									[regex]::Matches(
										$json,
										$extensionDirectoryPattern
									)
								)
								if ($extensionDirectoryMatches.Count -ne 1)
								{
									throw (
										"Expected one extensionDir in VSIX " +
										"entry '$($sourceEntry.FullName)'."
									)
								}
								$extensionDirectoryMatch =
									$extensionDirectoryMatches[0]
								$replacement =
									'"extensionDir":' +
									$stableVsixExtensionDirectoryJson
								$json = $json.Remove(
									$extensionDirectoryMatch.Index,
									$extensionDirectoryMatch.Length
								).Insert(
									$extensionDirectoryMatch.Index,
									$replacement
								)
								$bytes = [Text.Encoding]::UTF8.GetBytes($json)
								$output.Write($bytes, 0, $bytes.Length)
							}
							else
							{
								$input.CopyTo($output)
							}
						}
						finally
						{
							$output.Dispose()
							$input.Dispose()
						}
					}
				}
				finally
				{
					$destinationArchive.Dispose()
				}
			}
			finally
			{
				$destinationStream.Dispose()
			}
		}
		finally
		{
			$sourceArchive.Dispose()
		}
	}
	finally
	{
		$sourceStream.Dispose()
	}
}

function New-DeterministicZip
{
	param(
		[Parameter(Mandatory)][string]$SourceRoot,
		[Parameter(Mandatory)][string]$ArchivePath,
		[Parameter(Mandatory)][string]$ArchiveRoot
	)

	Add-Type -AssemblyName System.IO.Compression
	$archiveStream = [IO.File]::Create($ArchivePath)
	try
	{
		$archive = [IO.Compression.ZipArchive]::new(
			$archiveStream,
			[IO.Compression.ZipArchiveMode]::Create,
			$false
		)
		try
		{
			foreach ($file in Get-ChildItem `
				-LiteralPath $SourceRoot `
				-Recurse `
				-File |
				Sort-Object FullName)
			{
				$relative = [IO.Path]::GetRelativePath(
					$SourceRoot,
					$file.FullName
				).Replace("\", "/")
				$entry = $archive.CreateEntry(
					"$ArchiveRoot/$relative",
					[IO.Compression.CompressionLevel]::Optimal
				)
				$entry.LastWriteTime = $commitTime
				$entry.ExternalAttributes = 0
				$input = $file.OpenRead()
				$output = $entry.Open()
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
		}
		finally
		{
			$archive.Dispose()
		}
	}
	finally
	{
		$archiveStream.Dispose()
	}
}

foreach ($entry in $packageManifest.commonFiles)
{
	$source = Join-Path $repository $entry.source
	$destination = Join-Path $applicationStage $entry.destination
	if ($entry.normalizeText)
	{
		Copy-NormalizedTextFile `
			-Source $source `
			-Destination $destination
	}
	else
	{
		Copy-RequiredFile -Source $source -Destination $destination
	}
}
$helpIndex = Join-Path $helpPath "index.html"
if (!(Test-Path -LiteralPath $helpIndex -PathType Leaf))
{
	throw "Rendered help is missing: '$helpIndex'."
}
Copy-Item `
	-LiteralPath $helpPath `
	-Destination (Join-Path $applicationStage "help") `
	-Recurse

foreach ($name in $architectureManifest.applicationFiles)
{
	$source = Join-Path $buildPath $name
	$destination = Join-Path $applicationStage $name
	if ($name -ieq "WonderLeakVS.vsix")
	{
		if (!(Test-Path -LiteralPath $source -PathType Leaf))
		{
			throw "Required release input is missing: '$source'."
		}
		Copy-NormalizedArchive -Source $source -Destination $destination
	}
	else
	{
		Copy-RequiredFile -Source $source -Destination $destination
	}
	Copy-RequiredFile `
		-Source $destination `
		-Destination (Join-Path $auditStage $name)
}
Copy-RequiredFile `
	-Source (Join-Path $buildPath "WonderLeakVS.dll") `
	-Destination (Join-Path $auditStage "WonderLeakVS.dll")
foreach ($name in $packageManifest.debuggingTools)
{
	Copy-RequiredFile `
		-Source (Join-Path $dependencyPath "$Architecture\$name") `
		-Destination (Join-Path $applicationStage $name)
}
foreach ($name in $architectureManifest.symbolFiles)
{
	$source = Join-Path $buildPath $name
	Copy-RequiredFile `
		-Source $source `
		-Destination (Join-Path $symbolStage $name)
	Copy-RequiredFile `
		-Source $source `
		-Destination (Join-Path $auditStage $name)
}

$unsignedNotice = @"
WonderLeak $Version release artifacts are unsigned.

Windows will not display an authenticated publisher for the installer, EXEs,
DLLs, or Visual Studio extension. Verify the SHA-256 checksums and provenance
published on the canonical GitHub Release before running this software.
Checksums detect changed files; they do not establish an Authenticode identity.
"@
[IO.File]::WriteAllText(
	(Join-Path $applicationStage "UNSIGNED-RELEASE.txt"),
	$unsignedNotice.Replace("`r`n", "`n").TrimEnd() + "`n",
	[Text.UTF8Encoding]::new($false)
)

$installedFiles = @(
	Get-ChildItem -LiteralPath $applicationStage -Recurse -File |
		Sort-Object FullName |
		ForEach-Object {
			[ordered]@{
				path = [IO.Path]::GetRelativePath(
					$applicationStage,
					$_.FullName
				).Replace("\", "/")
				sha256 = (
					Get-FileHash -Algorithm SHA256 -LiteralPath $_.FullName
				).Hash.ToLowerInvariant()
			}
		}
)
$installedManifest = [ordered]@{
	schemaVersion = 1
	name = "WonderLeak"
	version = $Version
	architecture = $Architecture
	sourceCommit = $commit
	unsigned = $true
	files = $installedFiles
}
[IO.File]::WriteAllText(
	(Join-Path $applicationStage "PACKAGE-MANIFEST.json"),
	($installedManifest | ConvertTo-Json -Depth 6) + "`n",
	[Text.UTF8Encoding]::new($false)
)

& (Join-Path $PSScriptRoot "Test-ReleaseArtifacts.ps1") `
	-ArtifactRoot $auditStage `
	-CanonicalSourceRoot $packageManifest.canonicalSourceRoot `
	-AllowedEmail $packageManifest.approvedArtifactEmails `
	-RequirePdb

$portableName = "WonderLeak-$Version-$Architecture-portable.zip"
$symbolsName = "WonderLeak-$Version-$Architecture-symbols.zip"
$sbomName = "WonderLeak-$Version-$Architecture.spdx.json"
$notesName = "WonderLeak-$Version-RELEASE_NOTES.md"
$vsixName = "WonderLeak-$Version.vsix"
$portablePath = Join-Path $outputPath $portableName
$symbolsPath = Join-Path $outputPath $symbolsName
New-DeterministicZip `
	-SourceRoot $applicationStage `
	-ArchivePath $portablePath `
	-ArchiveRoot "WonderLeak-$Version-$Architecture"
New-DeterministicZip `
	-SourceRoot $symbolStage `
	-ArchivePath $symbolsPath `
	-ArchiveRoot "WonderLeak-$Version-$Architecture-symbols"
& (Join-Path $PSScriptRoot "Generate-Sbom.ps1") `
	-Version $Version `
	-Architecture $Architecture `
	-OutputPath (Join-Path $outputPath $sbomName)
if ($Architecture -eq "x64")
{
	Copy-NormalizedTextFile `
		-Source (Join-Path $repository "RELEASE_NOTES.md") `
		-Destination (Join-Path $outputPath $notesName)
	Copy-RequiredFile `
		-Source (Join-Path $applicationStage "WonderLeakVS.vsix") `
		-Destination (Join-Path $outputPath $vsixName)
}

$installerArguments = @(
	"/Qp",
	("/DStageRoot=" + $applicationStage),
	("/DDependencyRoot=" + $dependencyPath),
	("/DOutputRoot=" + $outputPath),
	("/DArchitecture=" + $Architecture),
	("/DAppVersion=" + $Version),
	(Join-Path $repository "release\WonderLeak.iss")
)
& $iscc @installerArguments
if ($LASTEXITCODE -ne 0)
{
	throw "Inno Setup failed with exit code $LASTEXITCODE."
}
$installerName = "WonderLeak-$Version-$Architecture-setup.exe"
$installerPath = Join-Path $outputPath $installerName
if (!(Test-Path -LiteralPath $installerPath -PathType Leaf))
{
	throw "Inno Setup did not produce '$installerPath'."
}
if (!$SkipInstallerTest)
{
	& (Join-Path $PSScriptRoot "Test-Installer.ps1") `
		-InstallerPath $installerPath `
		-ExpectedApplicationRoot $applicationStage
}

$primaryAssetNames = @(
	$installerName,
	$portableName,
	$symbolsName,
	$sbomName
)
if ($Architecture -eq "x64")
{
	$primaryAssetNames += @($notesName, $vsixName)
}
$assets = @(
	foreach ($name in $primaryAssetNames | Sort-Object)
	{
		$file = Get-Item -LiteralPath (Join-Path $outputPath $name)
		[ordered]@{
			name = $name
			size = $file.Length
			sha256 = (
				Get-FileHash -Algorithm SHA256 -LiteralPath $file.FullName
			).Hash.ToLowerInvariant()
		}
	}
)
$provenanceName = "WonderLeak-$Version-$Architecture.provenance.json"
$provenance = [ordered]@{
	schemaVersion = 1
	subject = "WonderLeak $Version $Architecture"
	source = [ordered]@{
		repository = "https://github.com/stephenfewer/WonderLeak"
		commit = $commit
		commitTimestampUtc = $commitTime.UtcDateTime.ToString(
			"yyyy-MM-ddTHH:mm:ssZ", [cultureinfo]::InvariantCulture
		)
		dirty = ($status.Count -ne 0)
	}
	build = [ordered]@{
		architecture = $Architecture
		configuration = "Release"
		canonicalSourceRoot = $packageManifest.canonicalSourceRoot
		powerShell = $PSVersionTable.PSVersion.ToString()
		innoSetup = $innoManifest.innoSetup.version
		innoCompilerSha256 = $innoManifest.innoSetup.compilerSha256
		unsigned = $true
	}
	materials = @(
		[ordered]@{
			name = "DEPENDENCIES.json"
			sha256 = (
				Get-FileHash `
					-Algorithm SHA256 `
					-LiteralPath (Join-Path $repository "DEPENDENCIES.json")
			).Hash.ToLowerInvariant()
		},
		[ordered]@{
			name = "release/dependencies.json"
			sha256 = (
				Get-FileHash `
					-Algorithm SHA256 `
					-LiteralPath (
						Join-Path $repository "release\dependencies.json"
					)
			).Hash.ToLowerInvariant()
		}
	)
	assets = $assets
}
[IO.File]::WriteAllText(
	(Join-Path $outputPath $provenanceName),
	($provenance | ConvertTo-Json -Depth 8) + "`n",
	[Text.UTF8Encoding]::new($false)
)

$checksumName = "WonderLeak-$Version-$Architecture-SHA256SUMS.txt"
$checksumFiles = @(
	Get-ChildItem -LiteralPath $outputPath -File |
		Where-Object Name -ne $checksumName |
		Sort-Object Name
)
$checksumLines = @(
	foreach ($file in $checksumFiles)
	{
		$hash = (
			Get-FileHash -Algorithm SHA256 -LiteralPath $file.FullName
		).Hash.ToLowerInvariant()
		"$hash *$($file.Name)"
	}
)
[IO.File]::WriteAllText(
	(Join-Path $outputPath $checksumName),
	($checksumLines -join "`n") + "`n",
	[Text.UTF8Encoding]::new($false)
)

& (Join-Path $PSScriptRoot "Test-ReleaseArtifacts.ps1") `
	-ArtifactRoot $outputPath `
	-CanonicalSourceRoot $packageManifest.canonicalSourceRoot `
	-AllowedEmail $packageManifest.approvedArtifactEmails

Write-Host (
	"Unsigned release package created at '$outputPath' from commit $commit."
)
