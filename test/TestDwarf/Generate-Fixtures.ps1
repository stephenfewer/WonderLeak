[CmdletBinding()]
param(
	[switch]$Update
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$requiredRustc = "rustc 1.94.1 (e408947bf 2026-03-25)"
$actualRustc = (rustc --version)
if ($actualRustc -ne $requiredRustc) {
	throw "Expected '$requiredRustc' but found '$actualRustc'."
}

$repository = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$source = Join-Path $PSScriptRoot "fixture.rs"
$temporary = Join-Path $repository "build\_build\TestDwarf"
$fixtureDirectory = Join-Path $PSScriptRoot "fixtures"
$sysroot = (rustc --print sysroot)
$linker = Join-Path $sysroot "lib\rustlib\x86_64-pc-windows-msvc\bin\rust-lld.exe"

if (!(Test-Path -LiteralPath $linker)) {
	throw "rust-lld was not found at $linker."
}

New-Item -ItemType Directory -Force -Path $temporary | Out-Null
if ($Update) {
	New-Item -ItemType Directory -Force -Path $fixtureDirectory | Out-Null
}

$fixtures = @(
	@{
		Name = "fixture-x86.exe"
		Target = "i686-pc-windows-gnu"
		Machine = "x86"
		ImageBase = "0x400000"
	},
	@{
		Name = "fixture-x64.exe"
		Target = "x86_64-pc-windows-gnu"
		Machine = "x64"
		ImageBase = "0x140000000"
	}
)

foreach ($fixture in $fixtures)
{
	$targetLibrary = Join-Path $sysroot "lib\rustlib\$($fixture.Target)\lib"
	if (!(Test-Path -LiteralPath $targetLibrary)) {
		throw "Install the $($fixture.Target) target with rustup before generating fixtures."
	}

	$object = Join-Path $temporary ($fixture.Name -replace "\.exe$", ".obj")
	$image = Join-Path $temporary $fixture.Name

	& rustc `
		$source `
		--crate-name wonderleak_dwarf_fixture `
		--target $fixture.Target `
		--remap-path-prefix "$repository=C:\src\WonderLeak" `
		-g `
		-C dwarf-version=4 `
		-C panic=abort `
		-C overflow-checks=no `
		-C codegen-units=1 `
		-C metadata=wonderleak-dwarf-fixture `
		--emit=obj `
		-o $object

	if ($LASTEXITCODE -ne 0) {
		throw "rustc failed for $($fixture.Target) with exit code $LASTEXITCODE."
	}

	& $linker `
		-flavor link `
		/debug:dwarf `
		/timestamp:0 `
		/entry:mainCRTStartup `
		/subsystem:console `
		/nodefaultlib `
		"/machine:$($fixture.Machine)" `
		"/base:$($fixture.ImageBase)" `
		"/out:$image" `
		$object

	if ($LASTEXITCODE -ne 0) {
		throw "rust-lld failed for $($fixture.Name) with exit code $LASTEXITCODE."
	}

	$checked = Join-Path $fixtureDirectory $fixture.Name
	if ($Update)
	{
		Copy-Item -LiteralPath $image -Destination $checked -Force
		Write-Host "Updated $checked"
	}
	else
	{
		if (!(Test-Path -LiteralPath $checked)) {
			throw "Checked fixture is missing: $checked"
		}

		$generatedHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $image).Hash
		$checkedHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $checked).Hash
		if ($generatedHash -ne $checkedHash) {
			throw "$($fixture.Name) is not reproducible: generated $generatedHash, checked $checkedHash."
		}

		Write-Host "Verified $($fixture.Name): $generatedHash"
	}
}
