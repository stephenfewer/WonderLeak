[CmdletBinding()]
param(
	[Parameter(Mandatory)][string]$InstallerPath,
	[Parameter(Mandatory)][string]$ExpectedApplicationRoot,
	[string]$TestRoot = (
		Join-Path $PSScriptRoot "..\build\_build\installer-roundtrip"
	)
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$installer = (Resolve-Path -LiteralPath $InstallerPath).Path
$expectedRoot = (Resolve-Path -LiteralPath $ExpectedApplicationRoot).Path
$testRootPath = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($TestRoot)
$run = [Guid]::NewGuid().ToString("N")
$installRoot = Join-Path $testRootPath $run
New-Item -ItemType Directory -Path $installRoot | Out-Null

$signature = Get-AuthenticodeSignature -LiteralPath $installer
if ($signature.Status -ne
	[Management.Automation.SignatureStatus]::NotSigned)
{
	throw "The WonderLeak installer must be explicitly unsigned."
}

function Get-RelativeFileHashes
{
	param([Parameter(Mandatory)][string]$Root)

	$result = [ordered]@{}
	foreach ($file in Get-ChildItem -LiteralPath $Root -Recurse -File |
		Sort-Object FullName)
	{
		if ($file.Name -match "^unins\d+\.(?:dat|exe|msg)$")
		{
			continue
		}
		$relative = [IO.Path]::GetRelativePath($Root, $file.FullName).
			Replace("\", "/")
		$result[$relative] = (
			Get-FileHash -Algorithm SHA256 -LiteralPath $file.FullName
		).Hash.ToLowerInvariant()
	}
	return $result
}

function Install-TestPackage
{
	param([string]$Phase)

	$logPath = Join-Path $testRootPath "$run-$Phase.log"
	$arguments = @(
		"/RELEASETEST",
		"/CURRENTUSER",
		"/VERYSILENT",
		"/SUPPRESSMSGBOXES",
		"/NORESTART",
		"/TASKS=",
		('/DIR="' + $installRoot + '"'),
		('/LOG="' + $logPath + '"')
	)
	$process = Start-Process `
		-FilePath $installer `
		-ArgumentList $arguments `
		-WindowStyle Hidden `
		-Wait `
		-PassThru
	if ($process.ExitCode -ne 0)
	{
		throw "Installer $Phase failed with exit code $($process.ExitCode)."
	}
}

function Assert-InstallationContents
{
	param([string]$Phase, [System.Collections.IDictionary]$Expected)

	$installed = Get-RelativeFileHashes -Root $installRoot
	foreach ($name in $Expected.Keys)
	{
		if ($installed[$name] -cne $Expected[$name])
		{
			throw "File missing or changed after ${Phase}: $name"
		}
	}
	foreach ($name in $installed.Keys)
	{
		if (!$Expected.Contains($name))
		{
			throw "Unexpected file after ${Phase}: $name"
		}
	}
}

$expected = Get-RelativeFileHashes -Root $expectedRoot
$packageCount = $expected.Count
foreach ($name in @("other.exe", "other.dll", "include/other.h", "help/sub/other.txt"))
{
	$path = Join-Path $installRoot $name
	New-Item -ItemType Directory -Force -Path (Split-Path -Parent $path) | Out-Null
	[IO.File]::WriteAllText($path, "$run $name")
}
$unrelated = Get-RelativeFileHashes -Root $installRoot
foreach ($name in $unrelated.Keys)
{
	$expected.Add($name, $unrelated[$name])
}
Install-TestPackage "install"
Assert-InstallationContents "install" $expected
# Force the second install to replace a packaged file in an existing installation.
[IO.File]::WriteAllText((Join-Path $installRoot "RELEASE_NOTES.md"), "Old version")
Install-TestPackage "upgrade"
Assert-InstallationContents "upgrade" $expected

$uninstaller = @(
	Get-ChildItem `
		-LiteralPath $installRoot `
		-Filter "unins*.exe" `
		-File
)
if ($uninstaller.Count -ne 1)
{
	throw "Expected exactly one generated uninstaller."
}
$uninstallProcess = Start-Process `
	-FilePath $uninstaller[0].FullName `
	-ArgumentList @(
		"/VERYSILENT",
		"/SUPPRESSMSGBOXES",
		"/NORESTART"
	) `
	-WindowStyle Hidden `
	-Wait `
	-PassThru
if ($uninstallProcess.ExitCode -ne 0)
{
	throw "Uninstaller round trip failed with exit code $($uninstallProcess.ExitCode)."
}

Assert-InstallationContents "uninstall" $unrelated
Write-Host (
	"Installer round trip passed: $packageCount audited files, " +
	"$($unrelated.Count) unrelated files preserved through install, upgrade and removal."
)
