[CmdletBinding()]
param(
	[string]$OutputDirectory = (
		Join-Path $PSScriptRoot "..\build\_build\help-html"
	),
	[string]$VirtualEnvironment = (
		Join-Path $PSScriptRoot "..\build\_build\docs-venv"
	),
	[string]$PythonExecutable = "python"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$outputPath = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$environmentPath = $PSCmdlet.GetUnresolvedProviderPathFromPSPath($VirtualEnvironment)
$requirements = Join-Path $repository "lib\docnado\requirements.txt"
$docnado = Join-Path $repository "lib\docnado\docnado\docnado.py"
$documentation = Join-Path $repository "docs\help"
$environmentPython = Join-Path $environmentPath "Scripts\python.exe"

if (!(Test-Path -LiteralPath $environmentPython -PathType Leaf))
{
	& $PythonExecutable -m venv $environmentPath
	if ($LASTEXITCODE -ne 0)
	{
		throw "Unable to create the documentation virtual environment."
	}
}

& $environmentPython -m pip install `
	--disable-pip-version-check `
	--require-hashes `
	--only-binary=:all: `
	-r $requirements
if ($LASTEXITCODE -ne 0)
{
	throw "Locked documentation dependency installation failed."
}
& $environmentPython -m pip check
if ($LASTEXITCODE -ne 0)
{
	throw "Documentation dependency consistency check failed."
}

Push-Location $documentation
try
{
	foreach ($arguments in @(
		@("--find-orphans"),
		@("--find-broken-links", "--skip-external-links"),
		@("--html", $outputPath)
	))
	{
		& $environmentPython $docnado @arguments
		if ($LASTEXITCODE -ne 0)
		{
			throw "Documentation validation/rendering failed."
		}
	}
}
finally
{
	Pop-Location
}

$index = Join-Path $outputPath "index.html"
if (!(Test-Path -LiteralPath $index -PathType Leaf))
{
	throw "Documentation rendering did not produce '$index'."
}
Write-Host "Documentation validated and rendered at $outputPath"
