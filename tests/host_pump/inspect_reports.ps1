# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

# Inspect the exact reports retained by both Host pump worker runs.
param(
    [Parameter(Mandatory)] [ValidateSet('Debug', 'Release')] [string] $Configuration,
    [Parameter(Mandatory)] [ValidateSet('x64', 'Win32')] [string] $Platform
)
$ErrorActionPreference = 'Stop'
$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$reader = $Platform
if ($Configuration -eq 'Release') {
    $reader = if ($Platform -eq 'x64') { 'Win32' } else { 'x64' }
}
& msbuild "$repository/visual_studio/MorphicSchemaFixture.vcxproj" /m:2 `
    "/p:Configuration=$Configuration" "/p:Platform=$reader" "/p:SolutionDir=$repository\" /v:minimal
if ($LASTEXITCODE -ne 0) { throw "Could not build the $reader inspection tool." }
$fixture = "$repository/build/bin/$reader/$Configuration/MorphicSchemaFixture.exe"
$folder = "$repository/build/pump-$Platform-$Configuration"
foreach ($workers in 1, 2) {
    $runs = @(Get-ChildItem -LiteralPath $folder -Directory -Filter "platform-report-$workers-*")
    if ($runs.Count -ne 1) { throw "Expected one Platform report run for $workers requested workers." }
    $run = $runs[0].FullName
    $headers = @{}
    foreach ($name in 'cold', 'refresh', 'historical', 'historical-refresh', 'reload') {
        $json = "$run/$name.json"
        & $fixture inspect-platform "$run/$name.bsd" $json
        if ($LASTEXITCODE -ne 0) { throw "Failed to inspect $Platform $name with $reader." }
        $report = Get-Content -LiteralPath $json -Raw -Encoding utf8 | ConvertFrom-Json -Depth 100
        $header = $report.instances.PlatformReportHeader.report.declaration
        if ($header.schema_version -ne 1 -or $header.platform -ne 'windows' -or
            $header.query_profile -ne 'windows_desktop_discovery_v1' -or !$header.platform_instance) {
            throw "Invalid inspected header in $json."
        }
        $headers[$name] = $header
        Write-Output "$Platform $Configuration read by $reader, workers $workers, $name instance $($header.platform_instance) capture $($header.capture_id) discovery $($header.discovery)"
    }
    if ($headers.cold.capture_id -ne 1 -or $headers.refresh.capture_id -ne 2 -or
        $headers.cold.platform_instance -ne $headers.refresh.platform_instance -or
        $headers.reload.platform_instance -eq $headers.cold.platform_instance -or $headers.reload.capture_id -ne 1) {
        throw "Unexpected Platform report lineage in $run."
    }
    foreach ($name in 'cold', 'refresh') {
        $held = if ($name -eq 'cold') { 'historical' } else { 'historical-refresh' }
        if ((Get-FileHash "$run/$name.json").Hash -ne (Get-FileHash "$run/$held.json").Hash) {
            throw "Historical $name inspection changed in $run."
        }
    }
    if ($headers.reload.discovery -eq 'captured') {
        & "$PSScriptRoot/check_report_desktop.ps1" -ReportJson "$run/reload.json"
    } elseif ($headers.reload.discovery -in 'unavailable', 'unsupported') {
        Write-Warning "Desktop comparison skipped because CCD discovery was $($headers.reload.discovery)."
    } else {
        throw "Unrecognised desktop discovery result in $run."
    }
}
