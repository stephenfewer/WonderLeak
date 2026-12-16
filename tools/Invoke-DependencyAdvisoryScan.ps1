[CmdletBinding()]
param(
	[string]$ManifestPath = (Join-Path $PSScriptRoot '..\DEPENDENCIES.json')
)

$ErrorActionPreference = 'Stop'

$manifest = Get-Content -LiteralPath $ManifestPath -Raw | ConvertFrom-Json
# The inventory lists direct NuGet references. Check the resolved versions
# of indirect packages too, including packages shared by several frameworks.
$lockPath = Join-Path $PSScriptRoot '..\src\VS\packages.lock.json'
$lock = Get-Content -LiteralPath $lockPath -Raw | ConvertFrom-Json
$purls = @(
	$manifest.dependencies.purl
	foreach ($framework in $lock.dependencies.PSObject.Properties)
	{
		foreach ($package in $framework.Value.PSObject.Properties)
		{
			"pkg:nuget/$($package.Name)@$($package.Value.resolved)"
		}
	}
) | Sort-Object -Unique
$queries = @(
	$purls | ForEach-Object {
		@{
			package = @{
				purl = $_
			}
		}
	}
)
$body = @{
	queries = $queries
} | ConvertTo-Json -Depth 5

$response = Invoke-RestMethod `
	-Method Post `
	-Uri $manifest.advisorySource `
	-ContentType 'application/json' `
	-Body $body

if ($response.results.Count -ne $queries.Count)
{
	throw "OSV returned $($response.results.Count) results for " +
		"$($queries.Count) dependency queries."
}

$findings = @()
for ($index = 0; $index -lt $response.results.Count; $index++)
{
	$vulnerabilities = @(
		$response.results[$index].vulns |
			Where-Object { $null -ne $_ -and -not [string]::IsNullOrWhiteSpace($_.id) }
	)
	foreach ($vulnerability in $vulnerabilities)
	{
		$findings += [pscustomobject]@{
			Dependency = $purls[$index]
			Id = $vulnerability.id
		}
	}
}

if ($findings.Count -ne 0)
{
	$findings | Format-Table -AutoSize | Out-String | Write-Host
	throw "OSV reported $($findings.Count) dependency advisory finding(s)."
}

Write-Output (
	"OSV exact-version scan passed for {0} distinct inventory and NuGet lock entries." -f
	$queries.Count
)
