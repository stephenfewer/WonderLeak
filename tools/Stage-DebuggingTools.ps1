[CmdletBinding()]
param(
	[Parameter(Mandatory)]
	[ValidateSet("x86", "x64")]
	[string]$Platform,
	[Parameter(Mandatory)]
	[ValidateSet("Debug", "Release")]
	[string]$Configuration,
	[string]$SourceRoot =
		(Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10\Debuggers"),
	[string]$OutputRoot =
		(Join-Path $PSScriptRoot "..\build")
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$source = $PSCmdlet.GetUnresolvedProviderPathFromPSPath((Join-Path $SourceRoot $Platform))
$destination = $PSCmdlet.GetUnresolvedProviderPathFromPSPath(
	(Join-Path $OutputRoot "$Platform\$Configuration")
)
$files = @("dbghelp.dll", "srcsrv.dll", "symsrv.dll", "symsrv.yes")

foreach ($file in $files)
{
	$path = Join-Path $source $file
	if (!(Test-Path -LiteralPath $path -PathType Leaf)) {
		throw "Missing Debugging Tools file '$path'. Install the Windows SDK " +
			"Debugging Tools for Windows feature for $Platform, or pass " +
			"-SourceRoot with a verified dependency directory."
	}

	if ($file -ne "symsrv.yes")
	{
		$signature = Get-AuthenticodeSignature -LiteralPath $path
		if ($signature.Status -ne
				[System.Management.Automation.SignatureStatus]::Valid -or
			$null -eq $signature.SignerCertificate -or
			$signature.SignerCertificate.Subject -notmatch
				"(^|, )O=Microsoft Corporation(,|$)") {
			throw "Expected a valid Microsoft signature on '$path'."
		}
	}
}

New-Item -ItemType Directory -Force -Path $destination | Out-Null
foreach ($file in $files)
{
	$sourceFile = Join-Path $source $file
	$destinationFile = Join-Path $destination $file
	if ((Test-Path -LiteralPath $destinationFile -PathType Leaf) -and
		(Get-FileHash -Algorithm SHA256 -LiteralPath $sourceFile).Hash -eq
			(Get-FileHash -Algorithm SHA256 -LiteralPath $destinationFile).Hash)
	{
		continue
	}

	Copy-Item -LiteralPath $sourceFile -Destination $destinationFile -Force
}

Write-Host "Staged $Platform Debugging Tools in $destination"
