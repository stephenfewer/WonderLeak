[CmdletBinding()]
param(
	[string]$ExpectedVersion,
	[switch]$ForPublication
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$header = Get-Content `
	-LiteralPath (Join-Path $repository "src\WonderLeakApplication.h") `
	-Raw
$parts = foreach ($name in @("MAJOR", "MINOR", "PATCH"))
{
	$pattern = "(?m)^#define\s+APPLICATION_VERSION_$name\s+(\d+)\s*$"
	if ($header -notmatch $pattern)
	{
		throw "Missing APPLICATION_VERSION_$name."
	}
	$Matches[1]
}
$headerVersion = $parts -join "."
if (!$PSBoundParameters.ContainsKey("ExpectedVersion"))
{
	$ExpectedVersion = $headerVersion
}
if ($headerVersion -cne $ExpectedVersion)
{
	throw "Application header version is '$headerVersion'."
}

$assembly = Get-Content `
	-LiteralPath (Join-Path $repository "src\VS\Properties\AssemblyInfo.cs") `
	-Raw
foreach ($attribute in @("AssemblyVersion", "AssemblyFileVersion"))
{
	if ($assembly -notmatch
		("\[assembly:\s*" + $attribute + "\(`"" +
			[regex]::Escape($ExpectedVersion) + "\.0`"\)\]"))
	{
		throw "$attribute is not synchronized to $ExpectedVersion."
	}
}

[xml]$vsix = Get-Content -LiteralPath (
	Join-Path $repository "src\VS\source.extension.vsixmanifest"
)
$namespace = [Xml.XmlNamespaceManager]::new($vsix.NameTable)
$namespace.AddNamespace(
	"vs",
	"http://schemas.microsoft.com/developer/vsx-schema/2011"
)
$identity = $vsix.SelectSingleNode(
	"/vs:PackageManifest/vs:Metadata/vs:Identity",
	$namespace
)
if ($null -eq $identity -or $identity.Version -cne $ExpectedVersion)
{
	throw "VSIX version is not synchronized to $ExpectedVersion."
}

$package = Get-Content `
	-LiteralPath (Join-Path $repository "release\package.json") `
	-Raw |
	ConvertFrom-Json
if ($package.version -cne $ExpectedVersion)
{
	throw "Release package version is not synchronized."
}

$releaseNotes = Get-Content `
	-LiteralPath (Join-Path $repository "RELEASE_NOTES.md") `
	-Raw
$currentNotes = ($releaseNotes -split '(?m)\r?\nVersion ', 2)[0]
if ($currentNotes -notmatch "(?i)unsigned" -or
	$currentNotes -notmatch "(?i)compatibility")
{
	throw "Expected a dated (yyyy-MM-dd) or Unreleased entry, unsigned notice and compatibility notes."
}
if ($releaseNotes -notmatch ('^Version ' + [regex]::Escape($ExpectedVersion) + ' \(([^)]+)\)\r?\n'))
{
	throw "The current release must be first in RELEASE_NOTES.md."
}
$releaseDate = $Matches[1]
if ($releaseDate -cne "Unreleased")
{
	[void][datetime]::ParseExact($releaseDate, "yyyy-MM-dd", [cultureinfo]::InvariantCulture)
}
if ($ForPublication -and $releaseDate -ceq "Unreleased")
{
	throw "Record the release date and validate that commit before publication."
}

$documentation = @(
	Get-ChildItem `
		-LiteralPath (Join-Path $repository "docs\help\docs") `
		-Recurse `
		-Filter "*.md" `
		-File
)
$invalidDocumentation = @(
	foreach ($file in $documentation)
	{
		$content = Get-Content -LiteralPath $file.FullName -Raw
		if ($content -notmatch
			("(?m)^version:\s+" + [regex]::Escape($ExpectedVersion) +
				"\s*$"))
		{
			[IO.Path]::GetRelativePath($repository, $file.FullName).
				Replace("\", "/")
		}
	}
)
if ($invalidDocumentation.Count -ne 0)
{
	throw (
		"Documentation version mismatch: " +
		($invalidDocumentation -join ", ")
	)
}

Write-Host (
	"Release metadata is synchronized to WonderLeak $ExpectedVersion across " +
	"source, VSIX, package, notes, and $($documentation.Count) help pages."
)
