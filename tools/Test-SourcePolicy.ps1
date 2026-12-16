[CmdletBinding()]
param(
	[string[]]$ArtifactPath
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$textExtensions = @(
	".bat", ".cmd", ".cpp", ".cs", ".css", ".h", ".html", ".ini", ".iss",
	".js", ".json", ".md", ".props", ".ps1", ".py", ".rb", ".rc", ".sln",
	".targets", ".toml", ".txt", ".vcxproj", ".cbproj", ".dproj", ".xml", ".yaml", ".yml"
)
$sourcePatterns = [ordered]@{
	"compiler signing option" = "(?i)(?:^|\s)/S[A-Za-z][A-Za-z0-9_-]*="
	"Authenticode signing tool" = "(?i)\b(?:signtool|vsixsigntool)\.exe\b"
	"tracked build-path sentinel" = "(?i)WONDERLEAK_PRIVATE_PATH_SENTINEL"
	"local user profile" = '(?i)[a-z]:[\\/]+Users[\\/]+(?![\\/]|Default[\\/]|Public[\\/])'
}

$violations = @()
$trackedFiles = @(& git -C $repository ls-files)
if ($LASTEXITCODE -ne 0)
{
	throw "Unable to enumerate tracked source files."
}

foreach ($relativePath in $trackedFiles)
{
	if ($textExtensions -notcontains [IO.Path]::GetExtension($relativePath))
	{
		continue
	}

	$fullPath = Join-Path $repository $relativePath
	$content = Get-Content -LiteralPath $fullPath -Raw
	foreach ($entry in $sourcePatterns.GetEnumerator())
	{
		# Both policy scripts define the sentinel used to detect leaked build paths.
		if ($entry.Key -eq "tracked build-path sentinel" -and
			$relativePath -in @("tools/Test-SourcePolicy.ps1", "tools/Test-ReleaseArtifacts.ps1"))
		{
			continue
		}
		if ($content -match $entry.Value)
		{
			$violations += "$relativePath contains $($entry.Key)."
		}
	}
}

$firstPartyNetworkLiterals = @(
	"URLDownloadToFile",
	"WinHttpOpen",
	"winhttp.dll",
	"urlmon.dll"
)

& (Join-Path $PSScriptRoot "Test-SessionFixturePrivacy.ps1")

foreach ($inputPath in $ArtifactPath)
{
	$resolved = Resolve-Path -LiteralPath $inputPath
	$artifactFiles =
		if (Test-Path -LiteralPath $resolved -PathType Container)
		{
			Get-ChildItem -LiteralPath $resolved -Recurse -File
		}
		else
		{
			Get-Item -LiteralPath $resolved
		}

	foreach ($artifactFile in $artifactFiles)
	{
		if ($artifactFile.Name -notmatch '^WonderLeak.*\.(?:dll|exe|vsix)$')
		{
			continue
		}

		$bytes = [IO.File]::ReadAllBytes($artifactFile.FullName)
		$ascii = [Text.Encoding]::ASCII.GetString($bytes)
		$unicode = [Text.Encoding]::Unicode.GetString($bytes)
		foreach ($literal in $firstPartyNetworkLiterals)
		{
			if ($ascii.Contains($literal, [StringComparison]::OrdinalIgnoreCase) -or
				$unicode.Contains($literal, [StringComparison]::OrdinalIgnoreCase))
			{
				$violations += "$($artifactFile.FullName) contains '$literal'."
			}
		}
	}
}

if ($violations.Count -ne 0)
{
	throw "Source/artifact policy violations:`n$($violations -join "`n")"
}

Write-Output (
	"Source policy validated across {0} tracked paths{1}." -f
	$trackedFiles.Count,
	$(if ($ArtifactPath) { " and supplied artifacts" } else { "" })
)
