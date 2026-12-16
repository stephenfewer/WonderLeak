#Requires -Version 7.2
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string]$Path
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

# Check the actual package presented to VSIX Installer, including the license
# file referenced by its manifest.
$archive = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $Path).Path)
try
{
	$stream = $archive.GetEntry("extension.vsixmanifest").Open()
	try
	{
		$manifest = [xml]::new()
		$manifest.Load($stream)
	}
	finally { $stream.Dispose() }

	$license = $manifest.PackageManifest.Metadata.License
	if ($license -cne "LICENSE.txt" -or @($archive.Entries | Where-Object FullName -CEQ $license).Count -ne 1)
	{
		throw "The VSIX manifest must reference one bundled LICENSE.txt."
	}

	$reader = [IO.StreamReader]::new($archive.GetEntry($license).Open())
	try
	{
		$expected = Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot "..\LICENSE.md")
		if ($reader.ReadToEnd() -cne $expected)
		{
			throw "The VSIX license differs from the repository MIT license."
		}
	}
	finally { $reader.Dispose() }
}
finally { $archive.Dispose() }

$range = "[17.0,19.0)"
$targets = $manifest.PackageManifest.Installation.InstallationTarget
$editions = "Microsoft.VisualStudio.Community", "Microsoft.VisualStudio.Pro", "Microsoft.VisualStudio.Enterprise"
if ($targets.Count -ne $editions.Count) { throw "Unexpected number of Visual Studio targets." }
foreach ($edition in $editions)
{
	$target = @($targets | Where-Object Id -CEQ $edition)
	if ($target.Count -ne 1 -or $target[0].Version -cne $range -or $target[0].ProductArchitecture -cne "amd64")
	{
		throw "Expected one amd64 target for $edition $range."
	}
}
$editor = @($manifest.PackageManifest.Prerequisites.Prerequisite |
	Where-Object Id -CEQ "Microsoft.VisualStudio.Component.CoreEditor")
if ($editor.Count -ne 1 -or $editor[0].Version -cne $range)
{
	throw "The Visual Studio core editor prerequisite must match $range."
}
Write-Host "Verified Visual Studio targets and MIT license in $Path."
