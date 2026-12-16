#Requires -Version 7.2
[CmdletBinding()]
param(
	[string]$FixtureRoot = (
		Join-Path $PSScriptRoot "..\test\TestSession\sessions"
	)
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$root = (Resolve-Path -LiteralPath $FixtureRoot).Path
$fixtures = @(Get-ChildItem -LiteralPath $root -Filter "*.wdls" -File)
if ($fixtures.Count -ne 11)
{
	throw "Expected exactly 11 historical session fixtures, found $($fixtures.Count)."
}

$base64Pattern = [regex]::new(
	"(?<![A-Za-z0-9+/])" +
	"(?:(?:[A-Za-z0-9+/]{4}){2,}" +
	"(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?)" +
	"(?![A-Za-z0-9+/=])",
	[Text.RegularExpressions.RegexOptions]::CultureInvariant
)
$profilePattern = [regex]::new(
	"(?i)(?:[A-Z]:)?[\\/]+Users[\\/]+" +
	"(?<name>[^\\/\x00;:=\r\n]+)",
	[Text.RegularExpressions.RegexOptions]::CultureInvariant
)
$environmentIdentityPattern = [regex]::new(
	"(?i)(?:USERNAME|USER)=(?<name>[A-Za-z0-9._-]+)",
	[Text.RegularExpressions.RegexOptions]::CultureInvariant
)
$emailPattern = [regex]::new(
	"(?i)\b[A-Z0-9._%+-]+@[A-Z0-9.-]+\.[A-Z]{2,}\b",
	[Text.RegularExpressions.RegexOptions]::CultureInvariant
)
$allowedProfiles = @(
	"All Users",
	"Default",
	"Default User",
	"Public"
)
$allowedEnvironmentIdentities = @("build", "NULL")
$violations = [Collections.Generic.List[string]]::new()
$decodedPayloads = 0

function Test-Payload
{
	param(
		[Parameter(Mandatory)][string]$Fixture,
		[Parameter(Mandatory)][byte[]]$Bytes,
		[Parameter(Mandatory)][string]$Kind
	)

	$text = [Text.Encoding]::Latin1.GetString($Bytes)
	$views = @($text, $text.Replace(([string][char]0), ""))
	foreach ($view in $views)
	{
		foreach ($match in $profilePattern.Matches($view))
		{
			$name = $match.Groups["name"].Value
			if ($allowedProfiles -notcontains $name)
			{
				$violations.Add(
					"$Fixture contains a non-public user profile in $Kind payload."
				)
			}
		}
		foreach ($match in $environmentIdentityPattern.Matches($view))
		{
			$name = $match.Groups["name"].Value
			if ($allowedEnvironmentIdentities -notcontains $name)
			{
				$violations.Add(
					"$Fixture contains a personal environment identity in $Kind payload."
				)
			}
		}
		if ($emailPattern.IsMatch($view))
		{
			$violations.Add(
				"$Fixture contains an email address in $Kind payload."
			)
		}
	}
}

foreach ($fixture in $fixtures)
{
	$bytes = [IO.File]::ReadAllBytes($fixture.FullName)
	Test-Payload -Fixture $fixture.Name -Bytes $bytes -Kind "serialized"

	$serialized = [Text.Encoding]::Latin1.GetString($bytes)
	foreach ($match in $base64Pattern.Matches($serialized))
	{
		$token = $match.Value
		if (($token.Length % 4) -ne 0)
		{
			continue
		}
		try
		{
			$decoded = [Convert]::FromBase64String($token)
		}
		catch
		{
			continue
		}
		if ([Convert]::ToBase64String($decoded) -cne $token)
		{
			continue
		}
		$decodedPayloads++
		Test-Payload `
			-Fixture $fixture.Name `
			-Bytes $decoded `
			-Kind "base64-decoded"
	}
}

if ($violations.Count -ne 0)
{
	throw (
		"Historical session fixture privacy violations:`n" +
		(($violations | Sort-Object -Unique) -join "`n")
	)
}

Write-Output (
	(
		"Historical session fixture privacy validated: {0} JSON/MessagePack " +
		"fixtures and {1} canonical base64 payloads contain no personal profile, " +
		"environment identity, or email address."
	) -f $fixtures.Count, $decodedPayloads
)
