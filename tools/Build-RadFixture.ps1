[CmdletBinding()]
param(
	[Parameter(Mandatory)]
	[ValidateSet("CppBuilder", "Delphi")]
	[string]$ProjectKind,
	[Parameter(Mandatory)]
	[ValidateSet("Build", "Clean")]
	[string]$Action,
	[Parameter(Mandatory)]
	[ValidateSet("Debug", "Release")]
	[string]$Configuration,
	[Parameter(Mandatory)]
	[ValidateSet("Win32", "Win64")]
	[string]$Platform,
	[string]$FinalOutputDir,
	[string]$StudioVersion
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$studioRoots = @(
	(Join-Path ${env:ProgramFiles(x86)} "Embarcadero\Studio"),
	(Join-Path $env:ProgramFiles "Embarcadero\Studio")
) | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Container) }

$requiredCompiler =
	if ($ProjectKind -eq "CppBuilder")
	{
		if ($Platform -eq "Win64") { "bcc64.exe" } else { "bcc32.exe" }
	}
	else
	{
		if ($Platform -eq "Win64") { "dcc64.exe" } else { "dcc32.exe" }
	}

$installations = foreach ($root in $studioRoots)
{
	foreach ($directory in Get-ChildItem -LiteralPath $root -Directory)
	{
		$rsvars = Join-Path $directory.FullName "bin\rsvars.bat"
		$compiler = Join-Path $directory.FullName "bin\$requiredCompiler"
		if ((Test-Path -LiteralPath $rsvars -PathType Leaf) -and
			(Test-Path -LiteralPath $compiler -PathType Leaf))
		{
			$parsedVersion = $null
			if ([Version]::TryParse($directory.Name, [ref]$parsedVersion))
			{
				[pscustomobject]@{
					Version = $parsedVersion
					Path = $directory.FullName
					Rsvars = $rsvars
					Compiler = $compiler
				}
			}
		}
	}
}

if ($StudioVersion)
{
	$requestedVersionText = $StudioVersion
	if ($requestedVersionText -match "^\d+$")
	{
		$requestedVersionText += ".0"
	}
	$requestedVersion = $null
	if (
		![Version]::TryParse(
			$requestedVersionText,
			[ref]$requestedVersion
		)
	)
	{
		throw "Invalid RAD Studio version '$StudioVersion'."
	}
	$installations = @(
		$installations |
			Where-Object { $_.Version -eq $requestedVersion }
	)
}

$installation = $installations |
	Sort-Object Version -Descending |
	Select-Object -First 1
if (!$installation)
{
	$requested = if ($StudioVersion) { " $StudioVersion" } else { "" }
	throw "No RAD Studio$requested installation with $requiredCompiler was found. " +
		"Install the required compiler or pass -StudioVersion for an installed version."
}

if ($ProjectKind -eq "CppBuilder")
{
	$project = Join-Path $repository "test\TestBCB\TestBCBGroup.groupproj"
	$target = if ($Action -eq "Build") { "TestBCB" } else { "TestBCB:Clean" }
	$outputProperty = "FinalOutputDir"
}
else
{
	$project = Join-Path $repository "test\TestDelphi\TestDelphi.dproj"
	$target = if ($Action -eq "Build") { "Build" } else { "Clean" }
	$outputProperty = "DCC_ExeOutput"
}

$arguments = @(
	"`"$project`"",
	"/nologo",
	"/consoleloggerparameters:Summary",
	"/target:$target",
	"/property:Config=$Configuration",
	"/property:Platform=$Platform"
)
if ($Action -eq "Build" -and $FinalOutputDir)
{
	$output = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($FinalOutputDir).TrimEnd(
		[IO.Path]::DirectorySeparatorChar,
		[IO.Path]::AltDirectorySeparatorChar
	) + [IO.Path]::DirectorySeparatorChar
	# Escape the trailing separator for the native MSBuild command-line parser.
	$arguments +=
		"/property:$outputProperty=`"$output$([IO.Path]::DirectorySeparatorChar)`""
}

$command = 'call "{0}" && msbuild {1}' -f
	$installation.Rsvars,
	($arguments -join " ")

Write-Host (
	"RAD Studio {0}: {1} {2} {3} ({4})" -f
	$installation.Version,
	$Action,
	$ProjectKind,
	$Platform,
	$installation.Compiler
)

& $env:ComSpec /d /s /c $command
if ($LASTEXITCODE -ne 0)
{
	throw "RAD Studio build failed with exit code $LASTEXITCODE."
}
