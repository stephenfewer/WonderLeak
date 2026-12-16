[CmdletBinding()]
param(
	[string]$Destination = (
		Join-Path $PSScriptRoot "..\build\_build\inno-setup"
	),
	[string]$Cache = (
		Join-Path $PSScriptRoot "..\build\_build\release-tools"
	)
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

function Assert-Sha256
{
	param(
		[Parameter(Mandatory)][string]$Path,
		[Parameter(Mandatory)][string]$Expected
	)

	$actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash
	if ($actual -ine $Expected)
	{
		throw "SHA-256 mismatch for '$Path': expected $Expected, found $actual."
	}
}

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$manifest = Get-Content -LiteralPath (
	Join-Path $repository "release\dependencies.json"
) -Raw | ConvertFrom-Json
$tool = $manifest.innoSetup

$destinationPath = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($Destination)
$cachePath = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($Cache)
New-Item -ItemType Directory -Path $cachePath -Force | Out-Null

$iscc = Join-Path $destinationPath "ISCC.exe"
if (Test-Path -LiteralPath $iscc -PathType Leaf)
{
	$installedHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $iscc).Hash
	if ($installedHash -ieq $tool.compilerSha256)
	{
		Write-Output "Verified Inno Setup $($tool.version) at $destinationPath"
		return
	}
	throw "Unexpected Inno Setup compiler at '$destinationPath'."
}

$installer = Join-Path $cachePath $tool.installer.name
if (-not (Test-Path -LiteralPath $installer -PathType Leaf) -or
	(Get-FileHash -Algorithm SHA256 -LiteralPath $installer).Hash -ine
		$tool.installer.sha256)
{
	Invoke-WebRequest `
		-UseBasicParsing `
		-Uri $tool.installer.url `
		-OutFile $installer
}
Assert-Sha256 -Path $installer -Expected $tool.installer.sha256

$signature = Get-AuthenticodeSignature -LiteralPath $installer
if ($signature.Status -ne [Management.Automation.SignatureStatus]::Valid -or
	$signature.SignerCertificate.Subject -notmatch
	'(^|,\s*)CN=Pyrsys B\.V\.(,|$)')
{
	throw "The pinned Inno Setup installer has an invalid or unexpected signature."
}
$installerVersion = (Get-Item -LiteralPath $installer).VersionInfo.ProductVersion.Trim()
if ($installerVersion -ne $tool.version)
{
	throw "Unexpected Inno Setup installer version '$installerVersion'."
}

New-Item -ItemType Directory -Path $destinationPath -Force | Out-Null
$arguments = @(
	"/PORTABLE=1",
	"/VERYSILENT",
	"/SUPPRESSMSGBOXES",
	"/NORESTART",
	"/CURRENTUSER",
	('/DIR="' + $destinationPath + '"')
)
$process = Start-Process `
	-FilePath $installer `
	-ArgumentList $arguments `
	-WindowStyle Hidden `
	-Wait `
	-PassThru
if ($process.ExitCode -ne 0)
{
	throw "Inno Setup installation failed with exit code $($process.ExitCode)."
}
if (-not (Test-Path -LiteralPath $iscc -PathType Leaf))
{
	throw "Inno Setup did not produce '$iscc'."
}
Assert-Sha256 -Path $iscc -Expected $tool.compilerSha256

Write-Output "Verified Inno Setup $($tool.version) at $destinationPath"
