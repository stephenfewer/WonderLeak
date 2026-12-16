[CmdletBinding()]
param(
	[string]$Destination =
		(Join-Path $PSScriptRoot "..\build\_release-dependencies"),
	[string]$CacheDirectory =
		(Join-Path $PSScriptRoot "..\build\_build\release-dependencies")
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$manifestPath = Join-Path $repository "release\dependencies.json"
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
$destinationPath = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($Destination)
$cachePath = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($CacheDirectory)

New-Item -ItemType Directory -Force -Path $destinationPath, $cachePath |
	Out-Null

function Assert-Sha256
{
	param(
		[Parameter(Mandatory)]
		[string]$Path,
		[Parameter(Mandatory)]
		[string]$Expected
	)

	if (!(Test-Path -LiteralPath $Path -PathType Leaf)) {
		throw "Required file is missing: $Path"
	}

	$actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash
	if ($actual -ine $Expected) {
		throw "SHA-256 mismatch for '$Path': expected $Expected, found $actual."
	}
}

function Assert-MicrosoftSignature
{
	param(
		[Parameter(Mandatory)]
		[string]$Path
	)

	$signature = Get-AuthenticodeSignature -LiteralPath $Path
	if ($signature.Status -ne [System.Management.Automation.SignatureStatus]::Valid ||
		$null -eq $signature.SignerCertificate ||
		$signature.SignerCertificate.Subject -notmatch
			"(^|, )O=Microsoft Corporation(,|$)") {
		throw "Expected a valid Microsoft Authenticode signature on '$Path'."
	}
}

function Get-VerifiedDownload
{
	param(
		[Parameter(Mandatory)]
		[object]$Entry,
		[Parameter(Mandatory)]
		[string]$Path
	)

	for ($attempt = 1; $attempt -le 2; $attempt++)
	{
		if ((Test-Path -LiteralPath $Path -PathType Leaf) -and
			(Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash -ieq $Entry.sha256) {
			break
		}

		$headers = @{}
		if ($attempt -eq 2) {
			Write-Warning "SHA-256 mismatch for $($Entry.name). Retrying once with cache revalidation."
			$headers["Cache-Control"] = "no-cache"
		}
		Write-Host "Downloading $($Entry.name) from its pinned Microsoft URL..."
		Invoke-WebRequest -Uri $Entry.url -OutFile $Path -Headers $headers
	}

	Assert-Sha256 -Path $Path -Expected $Entry.sha256
	Assert-MicrosoftSignature -Path $Path
}

foreach ($redistributable in $manifest.visualCppRedistributable.files)
{
	$cached = Join-Path $cachePath $redistributable.name
	Get-VerifiedDownload -Entry $redistributable -Path $cached

	$version = (Get-Item -LiteralPath $cached).VersionInfo.FileVersion
	if ($version -ne $manifest.visualCppRedistributable.version) {
		throw "Unexpected version '$version' in '$cached'."
	}
}

# The debugger MSIs contain their own cabinets. Keep the SDK layout path so
# existing verified downloads can be reused without running the SDK installer.
$installers = Join-Path $cachePath "sdk-layout\Installers"
New-Item -ItemType Directory -Force -Path $installers | Out-Null

foreach ($package in $manifest.debuggingTools.packages)
{
	$packagePath = Join-Path $installers $package.name
	Get-VerifiedDownload -Entry $package -Path $packagePath

	$architecture = $package.architecture
	$extractRoot = Join-Path $cachePath "debuggers-$architecture"
	$debuggersRoot =
		Join-Path $extractRoot "Windows Kits\10\Debuggers\$architecture"
	$expectedFiles = @(
		$manifest.debuggingTools.files |
			Where-Object { $_.architecture -eq $architecture }
	)

	$extractionValid = $true
	foreach ($file in $expectedFiles)
	{
		$path = Join-Path $debuggersRoot $file.name
		if (!(Test-Path -LiteralPath $path -PathType Leaf) -or
			(Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash -ine
				$file.sha256) {
			$extractionValid = $false
		}
	}

	if (!$extractionValid)
	{
		New-Item -ItemType Directory -Force -Path $extractRoot | Out-Null
		$log = Join-Path $cachePath "extract-$architecture.log"
		$arguments =
			"/a `"$packagePath`" /qn /norestart " +
			"TARGETDIR=`"$extractRoot`" /l*v `"$log`""

		$process = Start-Process `
			-FilePath (Join-Path $env:SystemRoot "System32\msiexec.exe") `
			-ArgumentList $arguments `
			-Wait `
			-PassThru `
			-WindowStyle Hidden
		if ($process.ExitCode -ne 0) {
			throw "Administrative extraction of '$($package.name)' failed " +
				"with exit code $($process.ExitCode). See '$log'."
		}
	}

	$architectureDestination = Join-Path $destinationPath $architecture
	New-Item -ItemType Directory -Force -Path $architectureDestination |
		Out-Null

	foreach ($file in $expectedFiles)
	{
		$source = Join-Path $debuggersRoot $file.name
		Assert-Sha256 -Path $source -Expected $file.sha256
		if ($file.name -ne "symsrv.yes") {
			Assert-MicrosoftSignature -Path $source
		}
		Copy-Item `
			-LiteralPath $source `
			-Destination (Join-Path $architectureDestination $file.name) `
			-Force
	}
}

foreach ($redistributable in $manifest.visualCppRedistributable.files)
{
	$architectureDestination =
		Join-Path $destinationPath $redistributable.architecture
	New-Item -ItemType Directory -Force -Path $architectureDestination |
		Out-Null
	Copy-Item `
		-LiteralPath (Join-Path $cachePath $redistributable.name) `
		-Destination (
			Join-Path $architectureDestination $redistributable.name
		) `
		-Force
}

Copy-Item `
	-LiteralPath $manifestPath `
	-Destination (Join-Path $destinationPath "dependencies.json") `
	-Force

Write-Host "Verified release dependencies staged at $destinationPath"
