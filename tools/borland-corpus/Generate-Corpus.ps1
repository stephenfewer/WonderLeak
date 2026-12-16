[CmdletBinding()]
param(
	[string]$BdsBin = "${env:ProgramFiles(x86)}\Embarcadero\Studio\22.0\bin"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$source = Join-Path $PSScriptRoot "corpus.cpp"
$repository = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$output = Join-Path $repository "build\_build\borland-corpus"
$expected = Join-Path $PSScriptRoot "expected\borland.tsv"

New-Item -ItemType Directory -Force -Path $output | Out-Null

$compilers = @(
	@{ Name = "bcc32"; Arguments = @("-q", "-c") },
	@{ Name = "bcc32c"; Arguments = @("-c") },
	@{ Name = "bcc32x"; Arguments = @("-c") },
	@{ Name = "bcc64"; Arguments = @("-c") }
)

function Invoke-Checked
{
	param(
		[string]$Tool,
		[string[]]$Arguments
	)

	& $Tool @Arguments
	if ($LASTEXITCODE -ne 0) {
		throw "$Tool failed with exit code $LASTEXITCODE."
	}
}

function Get-OmfNames
{
	param(
		[string]$Tdump,
		[string]$Object,
		[switch]$Raw
	)

	$arguments = @("-q", "-oiCOMDEF")
	if ($Raw) {
		$arguments += "-m"
	}
	$arguments += $Object

	$lines = & $Tdump @arguments
	if ($LASTEXITCODE -ne 0) {
		throw "$Tdump failed with exit code $LASTEXITCODE."
	}

	$names = @()
	foreach ($line in $lines)
	{
		if ($line -match "Name:\s+\d+:\s+'(?<Name>.*?)'\s+virtual") {
			$names += $Matches.Name
		}
	}

	return $names
}

$rows = @()
$tdump = Join-Path $BdsBin "tdump.exe"
$tdump64 = Join-Path $BdsBin "tdump64.exe"

foreach ($compiler in $compilers)
{
	$executable = Join-Path $BdsBin ($compiler.Name + ".exe")
	if (!(Test-Path -LiteralPath $executable)) {
		throw "Compiler not found: $executable"
	}

	$object = Join-Path $output ($compiler.Name + ".obj")
	$arguments = @($compiler.Arguments)
	if ($compiler.Name -eq "bcc32") {
		$arguments += "-o$object"
	}
	else {
		$arguments += @("-o", $object)
	}
	$arguments += $source

	Write-Host "Compiling $($compiler.Name): $executable $($arguments -join ' ')"
	Invoke-Checked -Tool $executable -Arguments $arguments

	$version = (Get-Item -LiteralPath $executable).VersionInfo.FileVersion

	if ($compiler.Name -ne "bcc64")
	{
		$raw = Get-OmfNames -Tdump $tdump -Object $object -Raw
		$display = Get-OmfNames -Tdump $tdump -Object $object

		if ($raw.Count -ne $display.Count) {
			throw "$($compiler.Name) produced $($raw.Count) raw names but $($display.Count) display names."
		}

		for ($index = 0; $index -lt $raw.Count; $index++)
		{
			$expectedDisplay = $display[$index]

			# Studio 22 tdump truncates classic Pascal display names and prints
			# an internal numeric marker. The signature grammar and the source
			# declaration independently establish the intended display.
			if ($raw[$index] -eq "@WL_CORPUS@CALL_PASCAL`$QI") {
				$expectedDisplay = "__pascal WL_CORPUS::CALL_PASCAL(int)"
			}

			$rows += [pscustomobject]@{
				Compiler = $compiler.Name
				Version = $version
				Mangled = $raw[$index]
				Display = $expectedDisplay
			}
		}
	}
	else
	{
		# tdump64 returns 1 after a successful string-table dump, so validate
		# the output instead of its legacy exit code.
		$strings = & $tdump64 -su $object 2>$null
		$itanium = @(
			$strings |
				ForEach-Object {
					if ($_ -match "^(?:\.text\.)?(?<Name>_Z[A-Za-z0-9_]+)$") {
						$Matches.Name
					}
				} |
				Sort-Object -Unique
		)

		if ($itanium.Count -eq 0) {
			throw "bcc64 did not produce any Itanium symbols."
		}

		foreach ($name in $itanium)
		{
			$rows += [pscustomobject]@{
				Compiler = $compiler.Name
				Version = $version
				Mangled = $name
				Display = "(Itanium; see expected/itanium.tsv)"
			}
		}
	}
}

$generated = Join-Path $output "corpus.generated.tsv"
$rows | Export-Csv -LiteralPath $generated -Delimiter "`t" -NoTypeInformation

$oracle = Import-Csv -LiteralPath $expected -Delimiter "`t"
$itaniumOracle = Import-Csv -LiteralPath (Join-Path $PSScriptRoot "expected\itanium.tsv") -Delimiter "`t"
$oracleKeys = @{}
foreach ($entry in $oracle) {
	$oracleKeys[$entry.Mangled + "`0" + $entry.Display] = $true
}
$itaniumKeys = @{}
foreach ($entry in $itaniumOracle) {
	$itaniumKeys[$entry.Mangled] = $true
}

foreach ($row in $rows | Where-Object { $_.Compiler -ne "bcc64" })
{
	# Classic anonymous-namespace components include a per-build discriminator.
	# Preserve the exact value in the generated evidence while normalizing it
	# only for comparison with the stable checked oracle.
	$normalizedMangled = $row.Mangled -replace "__UNNS__corpus_[0-9a-f]+", "__UNNS__corpus_<hash>"
	$normalizedDisplay = $row.Display -replace "__UNNS__corpus_[0-9a-f]+", "__UNNS__corpus_<hash>"
	$key = $normalizedMangled + "`0" + $normalizedDisplay
	if (!$oracleKeys.ContainsKey($key)) {
		throw "Unreviewed Borland pair from $($row.Compiler): $($row.Mangled) => $($row.Display)"
	}
}

foreach ($row in $rows | Where-Object { $_.Compiler -eq "bcc64" })
{
	if (!$itaniumKeys.ContainsKey($row.Mangled)) {
		throw "Unreviewed Itanium name from bcc64: $($row.Mangled)"
	}
}

Write-Host "Validated $($rows.Count) compiler-produced symbols."
Write-Host "Generated corpus: $generated"
