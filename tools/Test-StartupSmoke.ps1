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
$executable = Join-Path $outputDirectory "WonderLeakGUI.exe"
if (!(Test-Path -LiteralPath $executable -PathType Leaf))
{
	throw "WonderLeakGUI.exe was not built: $executable"
}

function Invoke-GuiStartup
{
	param([string]$SettingsPath)

	# Settings falls back to the user profile if the requested file does not exist.
	if (!(Test-Path -LiteralPath $SettingsPath -PathType Leaf))
	{
		throw "Missing isolated settings file $SettingsPath"
	}

	$process = Start-Process `
		-FilePath $executable -WindowStyle Hidden `
		-ArgumentList @(
			"--startup-smoke",
			"-E", "--", # This is an option value, so the settings file still applies.
			"--settings",
			"`"$SettingsPath`""
		) `
		-PassThru
	if (!$process.WaitForExit(30000))
	{
		Stop-Process -Id $process.Id -Force
		throw "WonderLeak GUI startup smoke test timed out."
	}
	$process.Refresh()
	if ($process.ExitCode -ne 0)
	{
		throw "WonderLeak GUI startup smoke test failed with exit code " +
			"$($process.ExitCode)."
	}

	$children = @(
		Get-CimInstance Win32_Process `
			-Filter "ParentProcessId=$($process.Id)" |
			Where-Object ProcessId -ne $PID
	)
	if ($children.Count -ne 0)
	{
		throw "WonderLeak GUI startup unexpectedly created child processes: " +
			"$($children.Name -join ', ')."
	}
}

$smokeDirectory =
	Join-Path $repository "build\_build\startup-smoke\$Platform\$Configuration"
New-Item -ItemType Directory -Force -Path $smokeDirectory | Out-Null
$settingsPath = Join-Path $smokeDirectory "legacy-settings.json"
$legacySettings = [ordered]@{
	WonderLeak = [ordered]@{
		major = 1
		minor = 4
		patch = 0
		arch = $Platform
	}
	Core = [ordered]@{
		LastUpdate = 123456789
	}
	Symbols = [ordered]@{
		PDB = [ordered]@{
			UseSourceServer = $true
		}
	}
	UI = [ordered]@{
		AutoUpdate = $true
	}
}
[IO.File]::WriteAllText(
	$settingsPath,
	($legacySettings | ConvertTo-Json -Depth 4) + "`n",
	[Text.UTF8Encoding]::new($false)
)

Invoke-GuiStartup -SettingsPath $settingsPath

$savedSettings = Get-Content -LiteralPath $settingsPath -Raw |
	ConvertFrom-Json
if ($savedSettings.UI.PSObject.Properties.Name -contains "AutoUpdate")
{
	throw "The legacy AutoUpdate setting survived startup migration."
}
if ($savedSettings.Core.PSObject.Properties.Name -contains "LastUpdate")
{
	throw "The legacy LastUpdate setting survived startup migration."
}
$sourceServerSetting =
	$savedSettings.Symbols.PDB.PSObject.Properties["UseSourceServer"]
if ($null -ne $sourceServerSetting -and $sourceServerSetting.Value -ne $false)
{
	throw "The legacy source-server setting was not reset to the safe default."
}

$currentSettingsPath =
	Join-Path $smokeDirectory "current-settings.json"
$currentSettings = [ordered]@{
	WonderLeak = [ordered]@{
		major = 1
		minor = 5
		patch = 0
		arch = $Platform
	}
	Symbols = [ordered]@{
		PDB = [ordered]@{
			UseSourceServer = $true
		}
	}
}
[IO.File]::WriteAllText(
	$currentSettingsPath,
	($currentSettings | ConvertTo-Json -Depth 4) + "`n",
	[Text.UTF8Encoding]::new($false)
)
Invoke-GuiStartup -SettingsPath $currentSettingsPath

$savedCurrentSettings =
	Get-Content -LiteralPath $currentSettingsPath -Raw |
		ConvertFrom-Json
if ($savedCurrentSettings.Symbols.PDB.UseSourceServer -ne $true)
{
	throw "The explicit 1.5 source-server opt-in was not preserved."
}

& (Join-Path $PSScriptRoot "Test-SourcePolicy.ps1") `
	-ArtifactPath $outputDirectory

Write-Output (
	"WonderLeak GUI startup completed with safe migrated settings and no child processes " +
	"($Platform $Configuration)."
)
