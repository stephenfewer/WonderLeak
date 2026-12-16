function Assert-ReleaseInputs
{
	param(
		[Parameter(Mandatory)][string]$Compiler,
		[Parameter(Mandatory)][string]$DependencyRoot,
		[Parameter(Mandatory)][string]$Architecture,
		[Parameter(Mandatory)][string[]]$DebuggingTools,
		[Parameter(Mandatory)][object]$Manifest
	)

	# Packaging also accepts previously staged inputs and custom directories.
	# Check the files the package and installer actually consume.
	$pins = @{}
	foreach ($entry in @($Manifest.debuggingTools.files) + @($Manifest.visualCppRedistributable.files))
	{
		if ($entry.architecture -eq $Architecture)
		{
			$pins.Add($entry.name, $entry.sha256)
		}
	}
	$files = @{ $Compiler = $Manifest.innoSetup.compilerSha256 }
	foreach ($name in $DebuggingTools + "vc_redist.$Architecture.exe")
	{
		$files.Add((Join-Path $DependencyRoot "$Architecture/$name"), $pins[$name])
	}
	foreach ($path in $files.Keys)
	{
		$hash = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
		if ($hash -ine $files[$path])
		{
			throw "Release input '$path' does not match release/dependencies.json."
		}
	}
}

function Assert-ProvenanceAssets
{
	param(
		[Parameter(Mandatory)][System.Collections.IDictionary]$Verified,
		[Parameter(Mandatory)][AllowEmptyCollection()][object[]]$Assets
	)

	# Consume the names of the files already checked against SHA256SUMS.
	# Each primary asset must appear exactly once, with its exact filename.
	$remaining = [Collections.Generic.HashSet[string]]::new(
		[string[]]$Verified.Keys, [StringComparer]::Ordinal
	)
	foreach ($asset in $Assets)
	{
		if (!$remaining.Remove($asset.name))
		{
			throw "Unexpected or duplicate provenance asset '$($asset.name)'."
		}
		$file = $Verified[$asset.name]
		if ($file.size -ne $asset.size -or $file.sha256 -cne $asset.sha256)
		{
			throw "Provenance identity mismatch for '$($asset.name)'."
		}
	}
	if ($remaining.Count)
	{
		throw "Missing provenance assets: $($remaining -join ', ')."
	}
}
