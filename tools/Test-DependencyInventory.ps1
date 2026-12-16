[CmdletBinding()]
param(
	[string]$ManifestPath = (Join-Path $PSScriptRoot '..\DEPENDENCIES.json')
)

$ErrorActionPreference = 'Stop'

function Get-NormalizedName
{
	param([Parameter(Mandatory)][string]$Name)

	return ($Name.ToLowerInvariant() -replace '[-_.]+', '-')
}

function Get-ContentSetHash
{
	param(
		[Parameter(Mandatory)][string]$RepositoryRoot,
		[Parameter(Mandatory)][string[]]$Paths
	)

	function Get-CanonicalFileHash
	{
		param(
			[Parameter(Mandatory)][string]$FullPath,
			[Parameter(Mandatory)][string]$RelativePath
		)

		$rawObject = (
			& git -C $RepositoryRoot hash-object --no-filters -- $FullPath
		).Trim()
		if ($LASTEXITCODE -ne 0)
		{
			throw "Unable to hash dependency file '$RelativePath'."
		}
		$filteredObject = (
			& git -C $RepositoryRoot `
				hash-object `
				"--path=$RelativePath" `
				-- `
				$FullPath
		).Trim()
		if ($LASTEXITCODE -ne 0)
		{
			throw "Unable to apply Git attributes to '$RelativePath'."
		}

		$bytes = [IO.File]::ReadAllBytes($FullPath)
		if ($rawObject -ne $filteredObject)
		{
			$canonical = [IO.MemoryStream]::new($bytes.Length)
			try
			{
				for ($index = 0; $index -lt $bytes.Length; $index++)
				{
					if (
						$bytes[$index] -eq 0x0d -and
						$index + 1 -lt $bytes.Length -and
						$bytes[$index + 1] -eq 0x0a
					)
					{
						continue
					}
					$canonical.WriteByte($bytes[$index])
				}
				$bytes = $canonical.ToArray()
			}
			finally
			{
				$canonical.Dispose()
			}

			$header = [Text.Encoding]::ASCII.GetBytes(
				"blob $($bytes.Length)`0"
			)
			$gitObject = [byte[]]::new($header.Length + $bytes.Length)
			[Array]::Copy($header, 0, $gitObject, 0, $header.Length)
			[Array]::Copy(
				$bytes,
				0,
				$gitObject,
				$header.Length,
				$bytes.Length
			)
			$normalizedObject = [Convert]::ToHexString(
				[Security.Cryptography.SHA1]::HashData($gitObject)
			).ToLowerInvariant()
			if ($normalizedObject -ne $filteredObject)
			{
				throw (
					"Dependency file '$RelativePath' uses an unsupported " +
					"Git content filter."
				)
			}
		}

		return [Convert]::ToHexString(
			[Security.Cryptography.SHA256]::HashData($bytes)
		).ToLowerInvariant()
	}

	$files = @()
	foreach ($relativePath in $Paths)
	{
		$fullPath = Join-Path $RepositoryRoot $relativePath
		if (Test-Path -LiteralPath $fullPath -PathType Container)
		{
			$gitPaths = @(
				& git -C $RepositoryRoot ls-files -- $relativePath
				& git -C $RepositoryRoot ls-files --others --exclude-standard -- $relativePath
			) | Sort-Object -Unique
			$files += $gitPaths | ForEach-Object {
				Join-Path $RepositoryRoot ($_ -replace '/', '\')
			}
		}
		elseif (Test-Path -LiteralPath $fullPath -PathType Leaf)
		{
			$files += $fullPath
		}
		else
		{
			throw "Dependency content path does not exist: $relativePath"
		}
	}

	$lines = @()
	foreach ($fullPath in $files | Sort-Object -Unique)
	{
		$relativePath = [IO.Path]::GetRelativePath($RepositoryRoot, $fullPath).Replace('\', '/')
		$fileHash = Get-CanonicalFileHash `
			-FullPath $fullPath `
			-RelativePath $relativePath
		$lines += "$fileHash  $relativePath"
	}

	$payload = [Text.Encoding]::UTF8.GetBytes(($lines -join "`n") + "`n")
	return [Convert]::ToHexString(
		[Security.Cryptography.SHA256]::HashData($payload)
	).ToLowerInvariant()
}

$manifestFile = (Resolve-Path -LiteralPath $ManifestPath).Path
$repositoryRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$manifest = Get-Content -LiteralPath $manifestFile -Raw | ConvertFrom-Json

if ($manifest.schemaVersion -ne 1)
{
	throw "Unsupported dependency manifest schema: $($manifest.schemaVersion)"
}

if ($manifest.advisorySource -ne 'https://api.osv.dev/v1/querybatch')
{
	throw "Unexpected dependency advisory source: $($manifest.advisorySource)"
}

$requiredResolvedFiles = @(
	'src/VS/packages.lock.json',
	'lib/docnado/requirements.txt',
	'rust-toolchain.toml',
	'release/dependencies.json',
	'.github/ci-dependencies.json'
)
foreach ($resolvedFile in $requiredResolvedFiles)
{
	if ($manifest.resolvedDependencyFiles -notcontains $resolvedFile)
	{
		throw "Resolved dependency file is not declared: $resolvedFile"
	}
	if (-not (Test-Path -LiteralPath (Join-Path $repositoryRoot $resolvedFile) -PathType Leaf))
	{
		throw "Resolved dependency file does not exist: $resolvedFile"
	}
}

$requiredFields = @(
	'id',
	'name',
	'upstream',
	'version',
	'sourceRevision',
	'license',
	'contentPaths',
	'modifications',
	'usage',
	'ships',
	'notice',
	'purl'
)

$shippingUses = @('runtime-static', 'documentation-runtime', 'release-package', 'runtime', 'runtime-prerequisite')
$ids = @{}
$hashMismatches = @()
$coveredPaths = [Collections.Generic.HashSet[string]]::new(
	[StringComparer]::OrdinalIgnoreCase
)

foreach ($dependency in $manifest.dependencies)
{
	foreach ($field in $requiredFields)
	{
		if ($null -eq $dependency.$field -or
			($dependency.$field -is [string] -and [string]::IsNullOrWhiteSpace($dependency.$field)))
		{
			throw "Dependency '$($dependency.id)' is missing required field '$field'."
		}
	}

	if ($ids.ContainsKey($dependency.id))
	{
		throw "Duplicate dependency id: $($dependency.id)"
	}
	$ids[$dependency.id] = $true
	$ships = @($dependency.usage | Where-Object { $_ -in $shippingUses }).Count -gt 0
	if ($dependency.ships -isnot [bool] -or $dependency.ships -ne $ships)
	{
		throw "Shipping status for '$($dependency.id)' disagrees with its usage."
	}

	if ($dependency.license -match '^(NOASSERTION|NONE|UNKNOWN)$')
	{
		throw "Dependency '$($dependency.id)' has an unresolved license."
	}

	foreach ($contentPath in $dependency.contentPaths)
	{
		$fullPath = Join-Path $repositoryRoot $contentPath
		if (-not (Test-Path -LiteralPath $fullPath))
		{
			throw "Dependency '$($dependency.id)' references missing path '$contentPath'."
		}
		[void]$coveredPaths.Add($contentPath.Replace('\', '/').TrimEnd('/'))
	}

	if ($dependency.notice -notmatch '^https?://')
	{
		$noticePath = Join-Path $repositoryRoot $dependency.notice
		if (-not (Test-Path -LiteralPath $noticePath -PathType Leaf))
		{
			throw "Dependency '$($dependency.id)' references missing notice '$($dependency.notice)'."
		}
	}

	if ($dependency.contentSha256)
	{
		$actualHash = Get-ContentSetHash -RepositoryRoot $repositoryRoot -Paths $dependency.contentPaths
		if ($actualHash -ne $dependency.contentSha256)
		{
			$hashMismatches += "Dependency '$($dependency.id)' content hash mismatch: " +
				"expected $($dependency.contentSha256), found $actualHash."
		}
	}
}

if ($hashMismatches.Count)
{
	throw ($hashMismatches -join "`n")
}

$trackedLibDirectories = @(
	& git -C $repositoryRoot ls-files 'lib/*' |
		ForEach-Object { ($_ -replace '\\', '/').Split('/')[0..1] -join '/' } |
		Sort-Object -Unique
)
foreach ($relativePath in $trackedLibDirectories)
{
	$covered = $coveredPaths |
		Where-Object { $_ -eq $relativePath -or $_.StartsWith("$relativePath/") } |
		Select-Object -First 1
	if (-not $covered)
	{
		throw "Vendored dependency directory is not inventoried: $relativePath"
	}
}

$documentationAssets = @(
	Get-ChildItem -LiteralPath (Join-Path $repositoryRoot 'docs\help\style\static\lib') -File
	Get-ChildItem -LiteralPath (Join-Path $repositoryRoot 'docs\help\style\static\fonts') -File
)
foreach ($asset in $documentationAssets)
{
	$relativePath = [IO.Path]::GetRelativePath($repositoryRoot, $asset.FullName).Replace('\', '/')
	$covered = $coveredPaths |
		Where-Object {
			$relativePath -eq $_ -or
			$relativePath.StartsWith("$($_)/", [StringComparison]::OrdinalIgnoreCase)
		} |
		Select-Object -First 1
	if (-not $covered)
	{
		throw "Documentation asset is not inventoried: $relativePath"
	}
}

$purls = @($manifest.dependencies.purl)
$lockPath = Join-Path $repositoryRoot 'src\VS\packages.lock.json'
$lock = Get-Content -LiteralPath $lockPath -Raw | ConvertFrom-Json
if ($lock.version -ne 1)
{
	throw "Unsupported NuGet lock file version: $($lock.version)"
}

$lockedDirectPackages = @{}
foreach ($framework in $lock.dependencies.PSObject.Properties)
{
	$packages = $framework.Value.PSObject.Properties
	foreach ($package in $packages)
	{
		$resolved = [string]$package.Value.resolved
		$contentHash = [string]$package.Value.contentHash
		if ([string]::IsNullOrWhiteSpace($resolved))
		{
			throw "NuGet lock entry '$($package.Name)' has no resolved version."
		}
		if ([string]::IsNullOrWhiteSpace($contentHash))
		{
			throw "NuGet lock entry '$($package.Name)' has no content hash."
		}
		try
		{
			$hashBytes = [Convert]::FromBase64String($contentHash)
		}
		catch
		{
			throw "NuGet lock entry '$($package.Name)' has an invalid content hash."
		}
		if ($hashBytes.Length -ne 64)
		{
			throw "NuGet lock entry '$($package.Name)' content hash is not SHA-512."
		}

		if ($package.Value.type -eq 'Direct')
		{
			if ($lockedDirectPackages.ContainsKey($package.Name) -and
				$lockedDirectPackages[$package.Name] -ne $resolved)
			{
				throw "NuGet package '$($package.Name)' resolves differently by framework."
			}
			$lockedDirectPackages[$package.Name] = $resolved
		}

		if ($package.Value.dependencies)
		{
			foreach ($dependencyName in $package.Value.dependencies.PSObject.Properties.Name)
			{
				if ($packages.Name -notcontains $dependencyName)
				{
					throw "NuGet lock entry '$($package.Name)' references missing dependency '$dependencyName'."
				}
			}
		}
	}
}

$declaredPackages = @{}
$projectFiles = @(
	& git -C $repositoryRoot ls-files '*.csproj' '*.vcxproj'
) | ForEach-Object { Get-Item -LiteralPath (Join-Path $repositoryRoot $_) }
foreach ($projectFile in $projectFiles)
{
	[xml]$project = Get-Content -LiteralPath $projectFile.FullName -Raw
	foreach ($packageReference in $project.SelectNodes("//*[local-name()='PackageReference']"))
	{
		$name = $packageReference.Include
		$version = $packageReference.Version
		if (-not $version)
		{
			$version = $packageReference.SelectSingleNode("*[local-name()='Version']").InnerText
		}
		if ([string]::IsNullOrWhiteSpace($name) -or [string]::IsNullOrWhiteSpace($version))
		{
			throw "PackageReference without an exact name/version in '$($projectFile.FullName)'."
		}
		$declaredPackages[$name] = $version
		$expected = "pkg:nuget/$name@$version"
		if ($purls -notcontains $expected)
		{
			throw "NuGet dependency is not inventoried: $name $version"
		}
		if (-not $lockedDirectPackages.ContainsKey($name))
		{
			throw "Direct NuGet dependency is missing from packages.lock.json: $name"
		}
		if ($lockedDirectPackages[$name] -ne $version)
		{
			throw "NuGet lock mismatch for '$name': declared $version, resolved $($lockedDirectPackages[$name])."
		}
	}
}
foreach ($lockedPackage in $lockedDirectPackages.GetEnumerator())
{
	if (-not $declaredPackages.ContainsKey($lockedPackage.Key))
	{
		throw "Direct NuGet lock entry has no PackageReference: $($lockedPackage.Key)"
	}
}

$pythonPackages = @{}
foreach ($dependency in $manifest.dependencies)
{
	if ($dependency.purl -match '^pkg:pypi/([^@]+)@(.+)$')
	{
		$name = Get-NormalizedName $Matches[1]
		if ($pythonPackages.ContainsKey($name) -or $dependency.version -ne $Matches[2])
		{
			throw "Duplicate Python package or inconsistent version: $($dependency.purl)"
		}
		$pythonPackages[$name] = $dependency.version
	}
}

$requirementsPath = Join-Path $repositoryRoot 'lib\docnado\requirements.txt'
foreach ($line in Get-Content -LiteralPath $requirementsPath)
{
	if ($line -match '^\s*([^#=<>!~\s]+)==([^\s#]+)')
	{
		$expectedName = Get-NormalizedName $Matches[1]
		$expectedVersion = $Matches[2]
		if ($pythonPackages[$expectedName] -ne $expectedVersion)
		{
			throw "Python dependency is not inventoried: $expectedName $expectedVersion"
		}
		$pythonPackages.Remove($expectedName)
	}
}
if ($pythonPackages.Count)
{
	throw "Inventoried Python packages missing from requirements.txt: $($pythonPackages.Keys -join ', ')"
}

$releaseManifest = Get-Content -LiteralPath (
	Join-Path $repositoryRoot 'release\dependencies.json'
) -Raw | ConvertFrom-Json
$packageManifest = Get-Content -LiteralPath (
	Join-Path $repositoryRoot 'release\package.json'
) -Raw | ConvertFrom-Json
$approvedArtifactEmails = @($packageManifest.approvedArtifactEmails)
if ($approvedArtifactEmails.Count -ne 1 -or
	$approvedArtifactEmails[0] -cne 'vivek.mt@gmail.com')
{
	throw 'Release artifact email exceptions must contain only the required udis86 license address.'
}
$innoSetup = $manifest.dependencies | Where-Object id -eq 'inno-setup'
$vcRuntime = $manifest.dependencies | Where-Object id -eq 'visual-cpp-redistributable'
$debuggingTools = $manifest.dependencies | Where-Object id -eq 'windows-debugging-tools'
if ($innoSetup.version -ne $releaseManifest.innoSetup.version -or
	$releaseManifest.innoSetup.compilerSha256 -notmatch '^[0-9a-f]{64}$' -or
	$releaseManifest.innoSetup.installer.sha256 -notmatch '^[0-9a-f]{64}$' -or
	$releaseManifest.innoSetup.installer.url -notmatch
		'^https://github\.com/jrsoftware/issrc/releases/download/')
{
	throw 'Inno Setup inventory does not match release/dependencies.json.'
}
if ($vcRuntime.version -ne $releaseManifest.visualCppRedistributable.version)
{
	throw 'Visual C++ redistributable inventory version does not match release/dependencies.json.'
}
if ($debuggingTools.version -ne $releaseManifest.debuggingTools.version)
{
	throw 'Debugging Tools inventory version does not match release/dependencies.json.'
}

$rustManifest = $manifest.dependencies | Where-Object id -eq 'rust-toolchain'
$rustToolchain = Get-Content -LiteralPath (
	Join-Path $repositoryRoot 'rust-toolchain.toml'
) -Raw
if ($rustToolchain -notmatch '(?m)^\s*channel\s*=\s*"([^"]+)"\s*$' -or
	$Matches[1] -ne $rustManifest.version)
{
	throw 'Rust inventory version does not match rust-toolchain.toml.'
}
$fixtureGenerator = Get-Content -LiteralPath (
	Join-Path $repositoryRoot 'test\TestDwarf\Generate-Fixtures.ps1'
) -Raw
if ($fixtureGenerator -notmatch [regex]::Escape($rustManifest.sourceRevision.Substring(0, 9)))
{
	throw 'Rust fixture generator revision does not match the dependency inventory.'
}
foreach ($target in @(
	'i686-pc-windows-gnu',
	'i686-pc-windows-msvc',
	'x86_64-pc-windows-gnu',
	'x86_64-pc-windows-msvc'
))
{
	if ($rustToolchain -notmatch [regex]::Escape('"' + $target + '"'))
	{
		throw "Rust target is not pinned in rust-toolchain.toml: $target"
	}
}

$workflowFiles = @(
	Get-ChildItem `
		-LiteralPath (Join-Path $repositoryRoot '.github\workflows') `
		-File |
		Where-Object Extension -in @('.yml', '.yaml')
)
$usedActions = @{}
foreach ($workflowFile in $workflowFiles)
{
	foreach ($line in Get-Content -LiteralPath $workflowFile.FullName)
	{
		if ($line -notmatch
			'^\s*uses:\s*([^@\s]+)@([^\s#]+)(?:\s+#\s*(\S+))?\s*$')
		{
			continue
		}

		$action = $Matches[1]
		$revision = $Matches[2]
		$tag = $Matches[3]
		if ($action.StartsWith('./'))
		{
			continue
		}
		if ($revision -notmatch '^[0-9a-f]{40}$')
		{
			throw "GitHub Action '$action' is not pinned to a full commit SHA " +
				"in '$($workflowFile.FullName)'."
		}
		if ([string]::IsNullOrWhiteSpace($tag))
		{
			throw "GitHub Action '$action@$revision' has no intended release tag comment."
		}

		$repository = ($action.Split('/')[0..1] -join '/')
		$actionPurl = "pkg:github/$repository@$revision"
		$inventoryEntry = $manifest.dependencies |
			Where-Object { $_.purl -eq $actionPurl } |
			Select-Object -First 1
		if (!$inventoryEntry)
		{
			throw "GitHub Action is not inventoried: $action@$revision"
		}
		if ($inventoryEntry.sourceRevision -ne $revision -or
			$inventoryEntry.version -ne $tag)
		{
			throw "GitHub Action inventory mismatch for '$action@$revision'."
		}
		$usedActions[$inventoryEntry.id] = $true
	}
}
foreach ($actionDependency in $manifest.dependencies |
	Where-Object { $_.usage -contains 'ci-action' })
{
	if (!$usedActions.ContainsKey($actionDependency.id))
	{
		throw "Inventoried GitHub Action is not used: $($actionDependency.id)"
	}
}

$dependabotPath = Join-Path $repositoryRoot '.github\dependabot.yml'
$dependabot = Get-Content -LiteralPath $dependabotPath -Raw
foreach ($ecosystem in @('github-actions', 'nuget'))
{
	if ($dependabot -notmatch
		"(?m)^\s*-\s+package-ecosystem:\s+$([regex]::Escape($ecosystem))\s*$")
	{
		throw "Dependabot is not configured for '$ecosystem'."
	}
}

$ciManifest = Get-Content -LiteralPath (
	Join-Path $repositoryRoot '.github\ci-dependencies.json'
) -Raw | ConvertFrom-Json
if ($ciManifest.schemaVersion -ne 1)
{
	throw "Unsupported CI dependency manifest schema: $($ciManifest.schemaVersion)"
}
$gitleaks = $manifest.dependencies | Where-Object id -eq 'gitleaks'
if ($ciManifest.gitleaks.version -ne $gitleaks.version)
{
	throw 'Gitleaks inventory version does not match .github/ci-dependencies.json.'
}
foreach ($asset in $ciManifest.gitleaks.assets.PSObject.Properties.Value)
{
	if ($asset.url -notmatch
		"^https://github\.com/gitleaks/gitleaks/releases/download/v$([regex]::Escape($gitleaks.version))/")
	{
		throw "Gitleaks asset does not use the pinned upstream release: $($asset.url)"
	}
	if ($asset.sha256 -notmatch '^[0-9a-f]{64}$')
	{
		throw "Gitleaks asset has an invalid SHA-256: $($asset.name)"
	}
}

$expectedSdk = ($manifest.dependencies | Where-Object id -eq 'windows-sdk').version
$nativeProjects = @(
	& git -C $repositoryRoot ls-files '*.vcxproj'
) | ForEach-Object { Get-Item -LiteralPath (Join-Path $repositoryRoot $_) }
foreach ($nativeProject in $nativeProjects)
{
	[xml]$project = Get-Content -LiteralPath $nativeProject.FullName -Raw
	$configurationTypes = @(
		$project.SelectNodes("//*[local-name()='ConfigurationType']") |
			ForEach-Object InnerText |
			Sort-Object -Unique
	)
	if ($configurationTypes.Count -eq 0 -or
		($configurationTypes | Where-Object { $_ -ne 'Makefile' }))
	{
		$sdkVersions = @(
			$project.SelectNodes("//*[local-name()='WindowsTargetPlatformVersion']") |
				ForEach-Object InnerText |
				Sort-Object -Unique
		)
		if ($sdkVersions.Count -ne 1 -or $sdkVersions[0] -ne $expectedSdk)
		{
			throw "Windows SDK is not pinned to $expectedSdk in '$($nativeProject.FullName)'."
		}
		$toolsets = @(
			$project.SelectNodes("//*[local-name()='PlatformToolset']") |
				ForEach-Object InnerText |
				Sort-Object -Unique
		)
		if ($toolsets.Count -ne 1 -or $toolsets[0] -ne 'v143')
		{
			throw "Platform toolset is not pinned to v143 in '$($nativeProject.FullName)'."
		}
	}
}

Write-Output (
	"Dependency inventory validated: {0} declared dependencies, {1} locked NuGet packages, {2} shipping components." -f
	$manifest.dependencies.Count,
	@(
		$lock.dependencies.PSObject.Properties |
			ForEach-Object { $_.Value.PSObject.Properties.Name } |
			Sort-Object -Unique
	).Count,
	@($manifest.dependencies | Where-Object ships).Count
)
