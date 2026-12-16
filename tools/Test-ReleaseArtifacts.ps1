[CmdletBinding()]
param(
	[Parameter(Mandatory)]
	[string]$ArtifactRoot,
	[string]$CanonicalSourceRoot = "C:\src\WonderLeak",
	[string[]]$ForbiddenValue = @(),
	[string[]]$AllowedEmail = @(),
	[switch]$RequirePdb
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$artifactRootPath = (Resolve-Path -LiteralPath $ArtifactRoot).Path
$canonicalSourceRootPath = $CanonicalSourceRoot.TrimEnd("\") + "\"
$maximumPdbStreams = 65536
$maximumArchiveEntries = 65536
$maximumArchiveEntryBytes = 1GB

function Read-UInt16
{
	param([byte[]]$Bytes, [int]$Offset)
	if ($Offset -lt 0 -or $Offset -gt $Bytes.Length - 2)
	{
		throw "Invalid 16-bit offset $Offset."
	}
	return [BitConverter]::ToUInt16($Bytes, $Offset)
}

function Read-UInt32
{
	param([byte[]]$Bytes, [int]$Offset)
	if ($Offset -lt 0 -or $Offset -gt $Bytes.Length - 4)
	{
		throw "Invalid 32-bit offset $Offset."
	}
	return [BitConverter]::ToUInt32($Bytes, $Offset)
}

function Get-ByteSlice
{
	param(
		[byte[]]$Bytes,
		[uint64]$Offset,
		[uint64]$Length,
		[string]$Description
	)

	if ($Offset -gt [uint64]$Bytes.Length -or
		$Length -gt [uint64]$Bytes.Length - $Offset -or
		$Length -gt [uint64][int]::MaxValue)
	{
		throw "$Description extends beyond its containing file."
	}
	$result = [byte[]]::new([int]$Length)
	if ($Length -ne 0)
	{
		[Array]::Copy(
			$Bytes,
			[int64]$Offset,
			$result,
			0,
			[int64]$Length
		)
	}
	return $result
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

	$rva64 = [uint64]$Rva
	$requiredSize64 = [uint64]$RequiredSize
	$sizeOfHeaders = [uint64](Read-UInt32 $Bytes ($OptionalOffset + 60))
	if ($rva64 -lt $sizeOfHeaders)
	{
		if ($requiredSize64 -gt $sizeOfHeaders - $rva64 -or
			$requiredSize64 -gt [uint64]$Bytes.Length - $rva64)
		{
			throw "PE header RVA extends beyond the file."
		}
		return [int]$rva64
	}

	$sectionTable = $OptionalOffset + $SizeOfOptionalHeader
	if ($NumberOfSections -le 0 -or $NumberOfSections -gt 96 -or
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
		if ($delta -gt $rawSize -or $requiredSize64 -gt $rawSize - $delta)
		{
			continue
		}
		$fileOffset = $rawOffset + $delta
		if ($fileOffset -gt [uint64][int]::MaxValue -or
			$requiredSize64 -gt [uint64]$Bytes.Length - $fileOffset)
		{
			throw "PE section data extends beyond the file."
		}
		return [int]$fileOffset
	}

	throw ("PE RVA 0x{0:X8} is not backed by file data." -f $Rva)
}

function Get-PeCodeViewRecord
{
	param([Parameter(Mandatory)][string]$Path)

	$bytes = [IO.File]::ReadAllBytes($Path)
	if ($bytes.Length -lt 64 -or
		$bytes[0] -ne [byte][char]"M" -or
		$bytes[1] -ne [byte][char]"Z")
	{
		throw "'$Path' is not a valid PE image."
	}
	$peOffset = [int](Read-UInt32 $bytes 0x3c)
	if ($peOffset -lt 0 -or $peOffset -gt $bytes.Length - 24 -or
		[Text.Encoding]::ASCII.GetString($bytes, $peOffset, 4) -ne
			"PE`0`0")
	{
		throw "'$Path' has an invalid PE header."
	}

	$numberOfSections = Read-UInt16 $bytes ($peOffset + 6)
	$sizeOfOptionalHeader = Read-UInt16 $bytes ($peOffset + 20)
	$optionalOffset = $peOffset + 24
	if ($optionalOffset + $sizeOfOptionalHeader -gt $bytes.Length)
	{
		throw "'$Path' has a truncated optional header."
	}
	$magic = Read-UInt16 $bytes $optionalOffset
	if ($magic -eq 0x20b)
	{
		$numberOfDirectoriesOffset = 108
		$dataDirectoriesOffset = 112
	}
	elseif ($magic -eq 0x10b)
	{
		$numberOfDirectoriesOffset = 92
		$dataDirectoriesOffset = 96
	}
	else
	{
		throw "'$Path' has an unsupported PE optional-header magic."
	}

	$debugDirectoryIndex = 6
	if ($sizeOfOptionalHeader -lt
		$dataDirectoriesOffset + (8 * ($debugDirectoryIndex + 1)) -or
		(Read-UInt32 $bytes (
			$optionalOffset + $numberOfDirectoriesOffset
		)) -le $debugDirectoryIndex)
	{
		return $null
	}
	$debugEntry = $optionalOffset + $dataDirectoriesOffset +
		(8 * $debugDirectoryIndex)
	$debugRva = Read-UInt32 $bytes $debugEntry
	$debugSize = Read-UInt32 $bytes ($debugEntry + 4)
	if ($debugRva -eq 0 -and $debugSize -eq 0)
	{
		return $null
	}
	if ($debugRva -eq 0 -or $debugSize -eq 0 -or
		$debugSize -gt 114688 -or ($debugSize % 28) -ne 0)
	{
		throw "'$Path' has an invalid PE debug directory."
	}
	$debugOffset = Convert-RvaToFileOffset `
		$bytes `
		$optionalOffset `
		$sizeOfOptionalHeader `
		$numberOfSections `
		$debugRva `
		([int]$debugSize)

	for ($offset = 0; $offset -lt [int]$debugSize; $offset += 28)
	{
		$entry = $debugOffset + $offset
		if ((Read-UInt32 $bytes ($entry + 12)) -ne 2)
		{
			continue
		}
		$dataSize = Read-UInt32 $bytes ($entry + 16)
		$dataRva = Read-UInt32 $bytes ($entry + 20)
		$dataOffset = Read-UInt32 $bytes ($entry + 24)
		if ($dataSize -lt 25 -or $dataSize -gt [uint32][int]::MaxValue)
		{
			throw "'$Path' has an invalid CodeView record size."
		}
		if ($dataOffset -eq 0 -and $dataRva -ne 0)
		{
			$dataOffset = Convert-RvaToFileOffset `
				$bytes `
				$optionalOffset `
				$sizeOfOptionalHeader `
				$numberOfSections `
				$dataRva `
				([int]$dataSize)
		}
		if ([uint64]$dataOffset -gt [uint64]$bytes.Length -or
			[uint64]$dataSize -gt [uint64]$bytes.Length - $dataOffset)
		{
			throw "'$Path' has an invalid CodeView record."
		}
		if ([Text.Encoding]::ASCII.GetString(
			$bytes,
			[int]$dataOffset,
			4
		) -ne "RSDS")
		{
			continue
		}
		$guidBytes = Get-ByteSlice $bytes ($dataOffset + 4) 16 "CodeView GUID"
		$age = Read-UInt32 $bytes ($dataOffset + 20)
		$nameLength = [int]$dataSize - 24
		if ($bytes[[int]$dataOffset + [int]$dataSize - 1] -ne 0)
		{
			throw "'$Path' has an unterminated CodeView PDB name."
		}
		$name = [Text.Encoding]::UTF8.GetString(
			$bytes,
			[int]$dataOffset + 24,
			$nameLength
		).TrimEnd([char]0)
		return [pscustomobject]@{
			Guid = [Guid]::new([byte[]]$guidBytes)
			Age = $age
			PdbName = $name
		}
	}

	return $null
}

function Get-PdbStreams
{
	param([Parameter(Mandatory)][string]$Path)

	$bytes = [IO.File]::ReadAllBytes($Path)
	$magic = "Microsoft C/C++ MSF 7.00`r`n" +
		([char]0x1a) + "DS`0`0`0"
	if ($bytes.Length -lt 56 -or
		[Text.Encoding]::ASCII.GetString($bytes, 0, 32) -ne $magic)
	{
		throw "'$Path' is not an MSF 7.0 Windows PDB."
	}
	$blockSize = Read-UInt32 $bytes 32
	$blockCount = Read-UInt32 $bytes 40
	$directoryBytes = Read-UInt32 $bytes 44
	$blockMapBlock = Read-UInt32 $bytes 52
	if ($blockSize -lt 512 -or $blockSize -gt 65536 -or
		($blockSize -band ($blockSize - 1)) -ne 0 -or
		$blockCount -eq 0 -or
		[uint64]$blockCount * $blockSize -gt [uint64]$bytes.Length -or
		$directoryBytes -gt [uint32][int]::MaxValue)
	{
		throw "'$Path' has an invalid MSF superblock."
	}

	$directoryBlockCount = [int][Math]::Ceiling(
		[double]$directoryBytes / $blockSize
	)
	$blockMapOffset = [uint64]$blockMapBlock * $blockSize
	if ([uint64]$directoryBlockCount * 4 -gt
		[uint64]$bytes.Length - $blockMapOffset)
	{
		throw "'$Path' has a truncated MSF directory block map."
	}
	$directory = [byte[]]::new([int]$directoryBytes)
	$copied = 0
	for ($index = 0; $index -lt $directoryBlockCount; ++$index)
	{
		$block = Read-UInt32 $bytes ([int]$blockMapOffset + (4 * $index))
		if ($block -ge $blockCount)
		{
			throw "'$Path' references an invalid MSF directory block."
		}
		$count = [Math]::Min([int]$blockSize, $directory.Length - $copied)
		[Array]::Copy(
			$bytes,
			[int64]$block * $blockSize,
			$directory,
			$copied,
			$count
		)
		$copied += $count
	}

	$streamCount = Read-UInt32 $directory 0
	if ($streamCount -lt 2 -or $streamCount -gt $maximumPdbStreams -or
		4 + ([uint64]$streamCount * 4) -gt [uint64]$directory.Length)
	{
		throw "'$Path' has an invalid PDB stream count."
	}
	$sizes = @()
	$directoryOffset = 4
	for ($index = 0; $index -lt $streamCount; ++$index)
	{
		$sizes += Read-UInt32 $directory $directoryOffset
		$directoryOffset += 4
	}

	$streams = New-Object System.Collections.Generic.List[object]
	for ($index = 0; $index -lt $streamCount; ++$index)
	{
		$size = $sizes[$index]
		if ($size -eq [uint32]::MaxValue)
		{
			$streams.Add($null)
			continue
		}
		if ($size -gt [uint32][int]::MaxValue)
		{
			throw "'$Path' contains an oversized PDB stream."
		}
		$streamBlockCount = [int][Math]::Ceiling(
			[double]$size / $blockSize
		)
		if ($directoryOffset + ([uint64]$streamBlockCount * 4) -gt
			[uint64]$directory.Length)
		{
			throw "'$Path' has a truncated PDB stream map."
		}
		$stream = [byte[]]::new([int]$size)
		$streamOffset = 0
		for ($blockIndex = 0;
			$blockIndex -lt $streamBlockCount;
			++$blockIndex)
		{
			$block = Read-UInt32 $directory $directoryOffset
			$directoryOffset += 4
			if ($block -ge $blockCount)
			{
				throw "'$Path' references an invalid PDB stream block."
			}
			$count = [Math]::Min(
				[int]$blockSize,
				$stream.Length - $streamOffset
			)
			[Array]::Copy(
				$bytes,
				[int64]$block * $blockSize,
				$stream,
				$streamOffset,
				$count
			)
			$streamOffset += $count
		}
		$streams.Add($stream)
	}
	if ($directoryOffset -gt $directory.Length)
	{
		throw "'$Path' has an invalid PDB stream directory."
	}
	return ,$streams.ToArray()
}

function Get-PdbIdentity
{
	param(
		[Parameter(Mandatory)][string]$Path,
		[Parameter(Mandatory)][object[]]$Streams
	)

	$info = $Streams[1]
	if ($null -eq $info -or $info.Length -lt 28)
	{
		throw "'$Path' has no valid PDB information stream."
	}
	return [pscustomobject]@{
		Guid = [Guid]::new([byte[]](
			Get-ByteSlice $info 12 16 "PDB GUID"
		))
		Age = Read-UInt32 $info 8
	}
}

function Test-BytesForPrivateData
{
	param(
		[Parameter(Mandatory)][AllowEmptyCollection()][byte[]]$Bytes,
		[Parameter(Mandatory)][string]$Description,
		[switch]$ScanCredentialAssignments,
		[switch]$ScanEmail
	)

	if ($Bytes.Length -eq 0)
	{
		return
	}
	$ascii = [Text.Encoding]::ASCII.GetString($Bytes)
	$unicode = [Text.Encoding]::Unicode.GetString($Bytes)
	foreach ($value in $script:forbiddenValues)
	{
		if ($ascii.Contains($value, [StringComparison]::OrdinalIgnoreCase) -or
			$unicode.Contains($value, [StringComparison]::OrdinalIgnoreCase))
		{
			throw "$Description contains forbidden value '$value'."
		}
	}
	foreach ($pattern in $script:forbiddenPatterns)
	{
		if ($ascii -match $pattern -or $unicode -match $pattern)
		{
			throw "$Description contains private data matching '$pattern'."
		}
	}
	if ($ScanCredentialAssignments -and
		($ascii -match $script:credentialPattern -or
			$unicode -match $script:credentialPattern))
	{
		throw "$Description contains a credential-like assignment."
	}
	if ($ScanEmail)
	{
		foreach ($match in [regex]::Matches(
			$ascii,
			$script:emailPattern
		))
		{
			if (!$script:allowedEmails.Contains($match.Value))
			{
				throw "$Description contains unapproved email '$($match.Value)'."
			}
		}
		foreach ($match in [regex]::Matches(
			$unicode,
			$script:emailPattern
		))
		{
			if (!$script:allowedEmails.Contains($match.Value))
			{
				throw "$Description contains unapproved email '$($match.Value)'."
			}
		}
	}
}

function Test-Archive
{
	param([Parameter(Mandatory)][string]$Path)

	Add-Type -AssemblyName System.IO.Compression
	$stream = [IO.File]::OpenRead($Path)
	try
	{
		$archive = [IO.Compression.ZipArchive]::new(
			$stream,
			[IO.Compression.ZipArchiveMode]::Read,
			$false
		)
		try
		{
			if ($archive.Entries.Count -gt $maximumArchiveEntries)
			{
				throw "'$Path' contains too many archive entries."
			}
			$names = [Collections.Generic.HashSet[string]]::new(
				[StringComparer]::OrdinalIgnoreCase
			)
			foreach ($entry in $archive.Entries)
			{
				$name = $entry.FullName.Replace("/", "\")
				if ([IO.Path]::IsPathRooted($name) -or
					$name.Split("\") -contains "..")
				{
					throw "'$Path' contains unsafe entry '$($entry.FullName)'."
				}
				if (!$names.Add($name))
				{
					throw "'$Path' contains duplicate entry '$($entry.FullName)'."
				}
				if ($name -match
					"(?i)(?:^|\\)(?:_xmlsignatures|package\\services\\digital-signature)(?:\\|$)" -or
					$name -match "(?i)\.(?:p7s|signature)$")
				{
					throw "'$Path' contains signature entry '$($entry.FullName)'."
				}
				if ($entry.Length -gt $maximumArchiveEntryBytes)
				{
					throw "'$Path' contains oversized entry '$($entry.FullName)'."
				}
				if ($entry.FullName.EndsWith("/"))
				{
					continue
				}
				$entryStream = $entry.Open()
				try
				{
					$memory = [IO.MemoryStream]::new()
					try
					{
						$entryStream.CopyTo($memory)
						Test-BytesForPrivateData `
							-Bytes $memory.ToArray() `
							-Description (
								"'$Path' entry '$($entry.FullName)'"
							) `
							-ScanCredentialAssignments:(
								[IO.Path]::GetExtension($entry.FullName) -in
									$script:textExtensions
							) `
							-ScanEmail:(
								[IO.Path]::GetExtension($entry.FullName) -in
									$script:textExtensions
							)
					}
					finally
					{
						$memory.Dispose()
					}
				}
				finally
				{
					$entryStream.Dispose()
				}
			}
		}
		finally
		{
			$archive.Dispose()
		}
	}
	finally
	{
		$stream.Dispose()
	}
}

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$userProfile = [Environment]::GetFolderPath(
	[Environment+SpecialFolder]::UserProfile
)
$forbiddenValues = @(
	$repository,
	$userProfile,
	"WONDERLEAK_PRIVATE_PATH_SENTINEL"
) + $ForbiddenValue |
	Where-Object {
		$_ -and
		!$canonicalSourceRootPath.StartsWith(
			$_.TrimEnd("\") + "\",
			[StringComparison]::OrdinalIgnoreCase
		)
	} |
	Select-Object -Unique
$forbiddenPatterns = @(
	"(?i)[A-Z]:\\Users\\(?!Default(?:\\|$)|Public(?:\\|$))",
	"(?i)(?:https?|ssh)://[^\s/]+(?:\.local|\.internal)(?:[/:]|$)"
)
$credentialPattern =
	"(?i)(?<![A-Z0-9_-])(?:password|passwd|pwd|token|secret|api[_-]?key)\s*[:=]\s*[^\s`"`']+"
$textExtensions = @(
	".config", ".css", ".csv", ".html", ".ini", ".iss", ".js", ".json",
	".log", ".md", ".props", ".ps1", ".py", ".targets", ".toml", ".tsv",
	".txt", ".xml", ".yaml", ".yml"
)
$emailPattern =
	"(?i)(?<![A-Z0-9._%+-])[A-Z0-9._%+-]+@[A-Z0-9.-]+\.[A-Z]{2,}(?![A-Z0-9.-])"
$allowedEmails = [Collections.Generic.HashSet[string]]::new(
	[StringComparer]::OrdinalIgnoreCase
)
foreach ($email in $AllowedEmail)
{
	if ($email -notmatch
		"(?i)^[A-Z0-9._%+-]+@[A-Z0-9.-]+\.[A-Z]{2,}$")
	{
		throw "Invalid approved artifact email '$email'."
	}
	$allowedEmails.Add($email) | Out-Null
}

$files = @(
	Get-ChildItem -LiteralPath $artifactRootPath -Recurse -File
)
if ($files.Count -eq 0)
{
	throw "No release artifacts were found under '$artifactRootPath'."
}

$pdbFiles = @($files | Where-Object Extension -IEQ ".pdb")
$pdbByName = @{}
foreach ($pdb in $pdbFiles)
{
	$key = $pdb.Name.ToLowerInvariant()
	if ($pdbByName.ContainsKey($key))
	{
		throw "Ambiguous release PDB name '$($pdb.Name)'."
	}
	$pdbByName[$key] = $pdb
}

$matchedPdbs = [Collections.Generic.HashSet[string]]::new(
	[StringComparer]::OrdinalIgnoreCase
)
$firstPartyPeCount = 0
foreach ($file in $files)
{
	$bytes = [IO.File]::ReadAllBytes($file.FullName)
	Test-BytesForPrivateData `
		-Bytes $bytes `
		-Description "'$($file.FullName)'" `
		-ScanCredentialAssignments:(
			$file.Extension -in $textExtensions
		) `
		-ScanEmail:(
			$file.Extension -in $textExtensions
		)

	if ($file.Extension -in @(".zip", ".vsix"))
	{
		Test-Archive -Path $file.FullName
	}
	if ($file.Name -notmatch "^WonderLeak.*\.(?:exe|dll)$")
	{
		continue
	}
	++$firstPartyPeCount
	$signature = Get-AuthenticodeSignature -LiteralPath $file.FullName
	if ($signature.Status -ne
		[Management.Automation.SignatureStatus]::NotSigned)
	{
		throw "'$($file.FullName)' must be explicitly unsigned."
	}
	$codeView = Get-PeCodeViewRecord -Path $file.FullName
	if ($null -eq $codeView)
	{
		if ($RequirePdb)
		{
			throw "'$($file.FullName)' has no RSDS CodeView record."
		}
		continue
	}
	$pdbName = [IO.Path]::GetFileName($codeView.PdbName)
	if (!$pdbByName.ContainsKey($pdbName.ToLowerInvariant()))
	{
		if ($RequirePdb)
		{
			throw "'$($file.FullName)' references missing PDB '$pdbName'."
		}
		continue
	}
	$pdb = $pdbByName[$pdbName.ToLowerInvariant()]
	[object[]]$streams = Get-PdbStreams -Path $pdb.FullName
	Write-Verbose (
		"Parsed {0} PDB streams from '{1}' ({2})." -f
			$streams.Count,
			$pdb.Name,
			(($streams | ForEach-Object {
				if ($null -eq $_) { "<null>" } else { $_.GetType().Name }
			} | Select-Object -First 4) -join ", ")
	)
	$identity = Get-PdbIdentity -Path $pdb.FullName -Streams $streams
	if ($identity.Guid -ne $codeView.Guid -or
		$identity.Age -ne $codeView.Age)
	{
		throw (
			"'$($pdb.FullName)' does not match '$($file.FullName)' " +
			"(PE $($codeView.Guid)/$($codeView.Age), " +
			"PDB $($identity.Guid)/$($identity.Age))."
		)
	}
	$hasCanonicalSource = $false
	for ($index = 0; $index -lt $streams.Count; ++$index)
	{
		$streamBytes = $streams[$index]
		if ($null -eq $streamBytes)
		{
			continue
		}
		Test-BytesForPrivateData `
			-Bytes $streamBytes `
			-Description "'$($pdb.FullName)' stream $index" `
			-ScanEmail
		$ascii = [Text.Encoding]::ASCII.GetString($streamBytes)
		$unicode = [Text.Encoding]::Unicode.GetString($streamBytes)
		if ($ascii.Contains(
			$canonicalSourceRootPath,
			[StringComparison]::OrdinalIgnoreCase
		) -or $unicode.Contains(
			$canonicalSourceRootPath,
			[StringComparison]::OrdinalIgnoreCase
		))
		{
			$hasCanonicalSource = $true
		}
		if ($ascii -match "(?i)(?:^|[/])srcsrv(?:$|[/])|SRCSRV:" -or
			$unicode -match "(?i)(?:^|[/])srcsrv(?:$|[/])|SRCSRV:" -or
			$ascii -match "(?i)sourcelink" -or
			$unicode -match "(?i)sourcelink")
		{
			throw "'$($pdb.FullName)' contains source-server/source-link data."
		}
	}
	if (!$hasCanonicalSource)
	{
		throw "'$($pdb.FullName)' has no canonical source-path record."
	}
	$matchedPdbs.Add($pdb.FullName) | Out-Null
}

if ($RequirePdb)
{
	$unmatchedPdbs = @(
		$pdbFiles |
			Where-Object { !$matchedPdbs.Contains($_.FullName) }
	)
	if ($unmatchedPdbs.Count -ne 0)
	{
		throw "Unmatched release PDBs: $($unmatchedPdbs.Name -join ', ')."
	}
}
if ($firstPartyPeCount -eq 0)
{
	throw "No first-party PE artifacts were found under '$artifactRootPath'."
}

Write-Host ((
	"Release artifact audit passed: {0} files, {1} first-party PE images, " +
	"{2} matching PDBs, all PDB streams and archive entries inspected."
) -f $files.Count, $firstPartyPeCount, $matchedPdbs.Count)
