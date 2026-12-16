[CmdletBinding()]
param(
	[ValidateSet("x86", "x64")]
	[string]$Platform = "x64",
	[ValidateSet("Debug", "Release")]
	[string]$Configuration = "Debug"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$outputDirectory = Join-Path $repository "build\$Platform\$Configuration"
if (!(Test-Path -LiteralPath $outputDirectory -PathType Container))
{
	throw "Build output directory was not found: $outputDirectory"
}

$highEntropyVa = 0x0020
$dynamicBase = 0x0040
$nxCompatible = 0x0100
$controlFlowGuard = 0x4000
$imageDebugTypeExtendedDllCharacteristics = 20
$extendedDllCharacteristicsCetCompat = 0x01
$pe32 = 0x010B
$pe32Plus = 0x020B

function Read-UInt16
{
	param([byte[]]$Bytes, [int]$Offset)
	if ($Offset -lt 0 -or $Offset -gt $Bytes.Length - 2)
	{
		throw "Invalid 16-bit PE offset $Offset."
	}
	return [BitConverter]::ToUInt16($Bytes, $Offset)
}

function Read-Int32
{
	param([byte[]]$Bytes, [int]$Offset)
	if ($Offset -lt 0 -or $Offset -gt $Bytes.Length - 4)
	{
		throw "Invalid 32-bit PE offset $Offset."
	}
	return [BitConverter]::ToInt32($Bytes, $Offset)
}

function Read-UInt32
{
	param([byte[]]$Bytes, [int]$Offset)
	if ($Offset -lt 0 -or $Offset -gt $Bytes.Length - 4)
	{
		throw "Invalid 32-bit PE offset $Offset."
	}
	return [BitConverter]::ToUInt32($Bytes, $Offset)
}

function Convert-RvaToFileOffset
{
	param(
		[byte[]]$Bytes,
		[int]$OptionalOffset,
		[int]$SizeOfOptionalHeader,
		[int]$NumberOfSections,
		[uint32]$Rva,
		[int]$RequiredSize
	)

	if ($RequiredSize -lt 0)
	{
		throw "Invalid negative PE data size."
	}

	$rva64 = [uint64]$Rva
	$requiredSize64 = [uint64]$RequiredSize
	$sizeOfHeaders = [uint64](Read-UInt32 $Bytes ($OptionalOffset + 60))
	if ($rva64 -lt $sizeOfHeaders)
	{
		if ($rva64 + $requiredSize64 -gt $sizeOfHeaders -or
			$rva64 + $requiredSize64 -gt [uint64]$Bytes.Length)
		{
			throw "PE header RVA extends beyond the file."
		}
		return [int]$rva64
	}

	$sectionTable = $OptionalOffset + $SizeOfOptionalHeader
	if ($NumberOfSections -lt 0 -or $NumberOfSections -gt 96 -or
		$sectionTable -lt 0 -or
		$sectionTable + (40 * $NumberOfSections) -gt $Bytes.Length)
	{
		throw "Invalid PE section table."
	}

	for ($section = 0; $section -lt $NumberOfSections; ++$section)
	{
		$sectionOffset = $sectionTable + (40 * $section)
		$virtualAddress = [uint64](Read-UInt32 $Bytes ($sectionOffset + 12))
		$rawSize = [uint64](Read-UInt32 $Bytes ($sectionOffset + 16))
		$rawOffset = [uint64](Read-UInt32 $Bytes ($sectionOffset + 20))

		if ($rva64 -lt $virtualAddress)
		{
			continue
		}
		$delta = $rva64 - $virtualAddress
		if ($delta -gt $rawSize -or
			$requiredSize64 -gt $rawSize - $delta)
		{
			continue
		}
		$fileOffset = $rawOffset + $delta
		if ($fileOffset + $requiredSize64 -gt [uint64]$Bytes.Length -or
			$fileOffset -gt [uint64][int]::MaxValue)
		{
			throw "PE section data extends beyond the file."
		}
		return [int]$fileOffset
	}

	throw ("PE RVA 0x{0:X8} is not backed by file data." -f $Rva)
}

function Test-CetCompatibility
{
	param(
		[byte[]]$Bytes,
		[int]$PeOffset,
		[int]$OptionalOffset,
		[int]$Magic
	)

	$numberOfSections = Read-UInt16 $Bytes ($PeOffset + 6)
	$sizeOfOptionalHeader = Read-UInt16 $Bytes ($PeOffset + 20)
	if ($numberOfSections -eq 0 -or $numberOfSections -gt 96 -or
		$OptionalOffset + $sizeOfOptionalHeader -gt $Bytes.Length)
	{
		throw "Invalid PE optional-header size."
	}

	$numberOfDirectoriesOffset =
		if ($Magic -eq $pe32Plus) { 108 } else { 92 }
	$dataDirectoriesOffset =
		if ($Magic -eq $pe32Plus) { 112 } else { 96 }
	$debugDirectoryIndex = 6
	$debugDirectoryEntryOffset =
		$dataDirectoriesOffset + (8 * $debugDirectoryIndex)
	if ($sizeOfOptionalHeader -lt
		$debugDirectoryEntryOffset + 8)
	{
		throw "PE optional header does not contain the debug data directory."
	}

	$numberOfDirectories =
		Read-UInt32 $Bytes ($OptionalOffset + $numberOfDirectoriesOffset)
	if ($numberOfDirectories -le $debugDirectoryIndex)
	{
		return $false
	}

	$debugRva = Read-UInt32 $Bytes (
		$OptionalOffset + $debugDirectoryEntryOffset
	)
	$debugSize = Read-UInt32 $Bytes (
		$OptionalOffset + $debugDirectoryEntryOffset + 4
	)
	if ($debugRva -eq 0 -and $debugSize -eq 0)
	{
		return $false
	}
	if ($debugRva -eq 0 -or $debugSize -eq 0 -or
		$debugSize -gt (28 * 4096) -or
		($debugSize % 28) -ne 0)
	{
		throw "Invalid PE debug-directory data."
	}

	$debugSizeInt = [int]$debugSize
	$debugOffset = Convert-RvaToFileOffset `
		$Bytes `
		$OptionalOffset `
		$sizeOfOptionalHeader `
		$numberOfSections `
		$debugRva `
		$debugSizeInt
	for ($offset = 0; $offset -lt $debugSizeInt; $offset += 28)
	{
		$entry = $debugOffset + $offset
		$type = Read-UInt32 $Bytes ($entry + 12)
		if ($type -ne $imageDebugTypeExtendedDllCharacteristics)
		{
			continue
		}

		$dataSize = Read-UInt32 $Bytes ($entry + 16)
		if ($dataSize -lt 1 -or $dataSize -gt 64)
		{
			throw "Invalid extended DLL-characteristics data size."
		}
		$addressOfRawData = Read-UInt32 $Bytes ($entry + 20)
		$pointerToRawData = Read-UInt32 $Bytes ($entry + 24)
		if ($pointerToRawData -ne 0)
		{
			$dataOffset = [uint64]$pointerToRawData
			if ($dataOffset + [uint64]$dataSize -gt
				[uint64]$Bytes.Length -or
				$dataOffset -gt [uint64][int]::MaxValue)
			{
				throw "Extended DLL-characteristics data exceeds the file."
			}
			$dataOffset = [int]$dataOffset
		}
		elseif ($addressOfRawData -ne 0)
		{
			$dataOffset = Convert-RvaToFileOffset `
				$Bytes `
				$OptionalOffset `
				$sizeOfOptionalHeader `
				$numberOfSections `
				$addressOfRawData `
				([int]$dataSize)
		}
		else
		{
			throw "Extended DLL-characteristics data has no address."
		}

		if (($Bytes[$dataOffset] -band
			$extendedDllCharacteristicsCetCompat) -ne 0)
		{
			return $true
		}
	}

	return $false
}

$binaries = @(
	Get-ChildItem -LiteralPath $outputDirectory -File |
		Where-Object Name -Match '^WonderLeak.*\.(?:dll|exe)$'
)
if ($binaries.Count -eq 0)
{
	throw "No first-party PE artifacts were found in $outputDirectory."
}
$expectedNames =
	if ($Platform -eq "x64")
	{
		@(
			"WonderLeakCLI.exe",
			"WonderLeakGUI.exe",
			"WonderLeakHook32.dll",
			"WonderLeakHook64.dll",
			"WonderLeakSymbols.exe",
			"WonderLeakTests.exe",
			"WonderLeakVS.dll"
		)
	}
	else
	{
		@(
			"WonderLeakCLI.exe",
			"WonderLeakGUI.exe",
			"WonderLeakHook32.dll",
			"WonderLeakSymbols.exe",
			"WonderLeakTests.exe",
			"WonderLeakVS.dll"
		)
	}
$actualNames = @($binaries.Name | Sort-Object)
$missingNames = @($expectedNames | Where-Object { $_ -notin $actualNames })
$unexpectedNames = @($actualNames | Where-Object { $_ -notin $expectedNames })
if ($missingNames.Count -ne 0 -or $unexpectedNames.Count -ne 0)
{
	throw (
		(
			"Unexpected first-party artifact set. Missing: [{0}]. " +
			"Unexpected: [{1}]."
		) -f
			($missingNames -join ", "),
			($unexpectedNames -join ", ")
	)
}

$failures = @()
$summaries = @()
foreach ($binary in $binaries)
{
	$bytes = [IO.File]::ReadAllBytes($binary.FullName)
	try
	{
		if ($bytes.Length -lt 64 -or
			$bytes[0] -ne [byte][char]'M' -or
			$bytes[1] -ne [byte][char]'Z')
		{
			throw "missing DOS signature"
		}
		$peOffset = Read-Int32 $bytes 0x3C
		if ($peOffset -lt 0 -or $peOffset -gt $bytes.Length - 96 -or
			[Text.Encoding]::ASCII.GetString($bytes, $peOffset, 4) -ne
				"PE`0`0")
		{
			throw "invalid PE signature or header offset"
		}

		$optionalOffset = $peOffset + 24
		$magic = Read-UInt16 $bytes $optionalOffset
		if ($magic -ne $pe32 -and $magic -ne $pe32Plus)
		{
			throw ("unknown optional-header magic 0x{0:X4}" -f $magic)
		}
		$characteristics = Read-UInt16 $bytes ($optionalOffset + 70)
		$cetCompatible = Test-CetCompatibility `
			$bytes `
			$peOffset `
			$optionalOffset `
			$magic

		$required = $dynamicBase -bor $nxCompatible
		$isManagedHost = $binary.Name -eq "WonderLeakVS.dll"
		if ($magic -eq $pe32Plus)
		{
			$required = $required -bor $highEntropyVa
		}
		if (!$isManagedHost)
		{
			$required = $required -bor $controlFlowGuard
		}
		$missing = $required -band (-bnot $characteristics)
		if ($missing -ne 0)
		{
			$failures += (
				(
					"{0} is missing required DLL characteristics " +
					"0x{1:X4} (actual 0x{2:X4})."
				) -f
					$binary.Name,
					$missing,
					$characteristics
			)
		}
		$cetRequired = !$isManagedHost -and $magic -eq $pe32Plus
		if ($cetRequired -and !$cetCompatible)
		{
			$failures += (
				(
					"{0} is missing the CET-compatible extended DLL " +
					"characteristic."
				) -f $binary.Name
			)
		}

		$summaries += (
			(
				"{0}: {1}, ASLR=yes, HighEntropyVA={2}, DEP=yes, " +
					"CFG={3}, CET={4}"
			) -f
				$binary.Name,
				$(if ($magic -eq $pe32Plus) { "PE32+" } else { "PE32" }),
				$(if ($magic -eq $pe32Plus) { "yes" }
					else { "not-applicable" }),
				$(if (($characteristics -band $controlFlowGuard) -ne 0)
					{ "yes" } else { "not-applicable" }),
				$(if ($cetCompatible) { "yes" }
					elseif ($cetRequired) { "no" }
					else { "not-applicable" })
		)
	}
	catch
	{
		$failures += "$($binary.Name): $($_.Exception.Message)"
	}
}

if ($failures.Count -ne 0)
{
	throw "Binary mitigation validation failed:`n$($failures -join "`n")"
}

Write-Output (
	"Validated PE mitigations for {0} artifacts ({1} {2})." -f
	$binaries.Count,
	$Platform,
	$Configuration
)
$summaries | Sort-Object | Write-Output
