#Requires -Version 7.2
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "ReleaseChecks.ps1")

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$version = (Get-Content -Raw -LiteralPath (Join-Path $repository "release/package.json") |
	ConvertFrom-Json).version
& (Join-Path $PSScriptRoot "Test-ReleaseMetadata.ps1") -ExpectedVersion $version

# Exercise the same relative paths callers use after changing PowerShell's
# location. .NET's process working directory can still be the repository root.
$output = Join-Path $repository "build/_build"
New-Item -ItemType Directory -Force -Path $output | Out-Null
$commitTime = [DateTimeOffset]::FromUnixTimeSeconds(
	[long](& git -C $repository show -s --format=%ct HEAD)
)
$expectedTime = $commitTime.ToString("u", [cultureinfo]::InvariantCulture).Replace(" ", "T")
$previousCulture = [cultureinfo]::CurrentCulture
Push-Location -LiteralPath $output
try
{
	# The default Thai calendar is 543 years ahead of the Gregorian calendar.
	[cultureinfo]::CurrentCulture = [cultureinfo]"th-TH"
	foreach ($arch in "x86", "x64")
	{
		$path = "sbom/WonderLeak-$version-$arch.spdx.json"
		& (Join-Path $PSScriptRoot "Generate-Sbom.ps1") `
			-Version $version -Architecture $arch -OutputPath $path
		if (!(Test-Path -LiteralPath $path -PathType Leaf))
		{
			throw "Expected the $arch SBOM at '$path' under '$output'."
		}
		if (!(Get-Content -Raw -LiteralPath $path).Contains($expectedTime))
		{
			throw "Expected the $arch SBOM creation time to match $expectedTime."
		}
	}
}
finally
{
	[cultureinfo]::CurrentCulture = $previousCulture
	Pop-Location
}

# The symbols and portable archives have distinct identities. Their order in
# the provenance file is immaterial, but every entry must appear exactly once.
$portable = @{ name = "portable.zip"; size = 10; sha256 = "a" * 64 }
$symbols = @{ name = "symbols.zip"; size = 20; sha256 = "b" * 64 }
$verified = @{ "portable.zip" = $portable; "symbols.zip" = $symbols }
Assert-ProvenanceAssets -Verified $verified -Assets @($symbols, $portable)
foreach ($invalid in @(
	@(),
	@($portable),
	@($symbols, $symbols),
	@($symbols, @{ name = "Portable.zip"; size = 10; sha256 = $portable.sha256 }),
	@($symbols, @{ name = "portable.zip"; size = 11; sha256 = $portable.sha256 }),
	@($symbols, @{ name = "portable.zip"; size = 10; sha256 = $symbols.sha256 })
))
{
	try
	{
		Assert-ProvenanceAssets -Verified $verified -Assets $invalid
	}
	catch
	{
		if ($_.Exception.Message -notmatch "provenance") { throw }
		continue
	}
	throw "Invalid provenance asset list was accepted."
}
Write-Host "Release provenance asset checks passed."

# Use tiny stand-ins so these checks require no downloads or installer runs.
$stage = Join-Path $output "release-input-checks"
New-Item -ItemType Directory -Force -Path (Join-Path $stage "x86") | Out-Null
$compiler = Join-Path $stage "compiler.bin"
$debugger = Join-Path $stage "x86/debugger.bin"
$runtime = Join-Path $stage "x86/vc_redist.x86.exe"
foreach ($file in $compiler, $debugger, $runtime)
{
	[IO.File]::WriteAllText($file, [IO.Path]::GetFileName($file))
}
$inputs = @{
	Compiler = $compiler
	DependencyRoot = $stage
	Architecture = "x86"
	DebuggingTools = @("debugger.bin")
	Manifest = @{
		innoSetup = @{ compilerSha256 = (Get-FileHash -LiteralPath $compiler).Hash }
		debuggingTools = @{ files = @(
			@{
				architecture = "x86"
				name = "debugger.bin"
				sha256 = (Get-FileHash -LiteralPath $debugger).Hash
			}
			@{ architecture = "x64"; name = "debugger.bin"; sha256 = "f" * 64 }
		) }
		visualCppRedistributable = @{ files = @(
			@{
				architecture = "x86"
				name = "vc_redist.x86.exe"
				sha256 = (Get-FileHash -LiteralPath $runtime).Hash
			}
		) }
	}
}
Assert-ReleaseInputs @inputs
foreach ($file in $compiler, $debugger, $runtime)
{
	[IO.File]::WriteAllText($file, "stale")
	try
	{
		Assert-ReleaseInputs @inputs
	}
	catch
	{
		if (!$_.Exception.Message.Contains("Release input '$file'")) { throw }
		continue
	}
	finally
	{
		[IO.File]::WriteAllText($file, [IO.Path]::GetFileName($file))
	}
	throw "Mismatched release input '$file' was accepted."
}
Remove-Item -LiteralPath $compiler, $debugger, $runtime
Write-Host "Staged release input checks passed."
