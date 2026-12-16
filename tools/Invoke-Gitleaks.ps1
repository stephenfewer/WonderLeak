[CmdletBinding()]
param(
	[string]$SourcePath = (Join-Path $PSScriptRoot ".."),
	[string]$ReportPath =
		(Join-Path $PSScriptRoot "..\build\_build\gitleaks.sarif"),
	[string]$CacheDirectory =
		(Join-Path $PSScriptRoot "..\build\_build\tools\gitleaks")
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path -LiteralPath $SourcePath).Path
$manifestPath = Join-Path $PSScriptRoot "..\.github\ci-dependencies.json"
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
$cache = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($CacheDirectory)
$report = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($ReportPath)

if (-not [Environment]::Is64BitOperatingSystem)
{
	throw "The pinned Gitleaks runner requires a 64-bit operating system."
}

$isWindowsPlatform = [Runtime.InteropServices.RuntimeInformation]::IsOSPlatform(
	[Runtime.InteropServices.OSPlatform]::Windows
)
$isLinuxPlatform = [Runtime.InteropServices.RuntimeInformation]::IsOSPlatform(
	[Runtime.InteropServices.OSPlatform]::Linux
)
$platform =
	if ($isWindowsPlatform)
	{
		"windows-x64"
	}
	elseif ($isLinuxPlatform)
	{
		"linux-x64"
	}
	else
	{
		throw "The pinned Gitleaks runner supports Windows x64 and Linux x64."
	}
$asset = $manifest.gitleaks.assets.$platform

New-Item -ItemType Directory -Force -Path $cache | Out-Null
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $report) |
	Out-Null

$archive = Join-Path $cache $asset.name
$archiveValid =
	(Test-Path -LiteralPath $archive -PathType Leaf) -and
	((Get-FileHash -Algorithm SHA256 -LiteralPath $archive).Hash -ieq
		$asset.sha256)
if (!$archiveValid)
{
	Invoke-WebRequest -Uri $asset.url -OutFile $archive
}

$archiveHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $archive).Hash
if ($archiveHash -ine $asset.sha256)
{
	throw "Gitleaks archive SHA-256 mismatch: expected $($asset.sha256), " +
		"found $archiveHash."
}

$executableName =
	if ($isWindowsPlatform) { "gitleaks.exe" } else { "gitleaks" }
$executable = Join-Path $cache $executableName
if (!(Test-Path -LiteralPath $executable -PathType Leaf))
{
	if ($isWindowsPlatform)
	{
		Expand-Archive -LiteralPath $archive -DestinationPath $cache -Force
	}
	else
	{
		& tar -xzf $archive -C $cache $executableName
		if ($LASTEXITCODE -ne 0)
		{
			throw "Unable to extract the pinned Gitleaks archive."
		}
	}
}

$version = (& $executable version).Trim()
if ($LASTEXITCODE -ne 0 -or $version -ne $manifest.gitleaks.version)
{
	throw "Unexpected Gitleaks version '$version'."
}

& $executable git $repository `
	--config (Join-Path $PSScriptRoot "..\.gitleaks.toml") `
	--redact=100 `
	--no-banner `
	--report-format sarif `
	--report-path $report
if ($LASTEXITCODE -ne 0)
{
	throw "Gitleaks found a secret or failed with exit code $LASTEXITCODE. " +
		"Review '$report'."
}

Write-Output "Gitleaks $version reported no findings in reachable history."
