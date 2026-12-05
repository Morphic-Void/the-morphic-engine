# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
#
# Match deliberately exercised failures by source, text and scenario interval.
# Incident IDs order the combined event/direct logs; file order cannot do so.

function Assert-HostDiagnostics([string] $Events, [string] $Runtime) {
    if (!$Events.Contains('Acquisition acceptance: shared borrows, deferred disposal, stale release and client exit passed')) {
        throw 'Generic asset acquisition acceptance did not complete.'
    }
    $audioSuccess = $Events.Contains('Executive: Module tests completed: 1 passed, 0 failed, 0 skipped')
    $audioSkipped = $Events.Contains('Executive: Audio unavailable: no real output device; test skipped')
    if (($audioSuccess -eq $audioSkipped) -or ($audioSkipped -and !$Events.Contains('Executive: Module tests completed: 0 passed, 0 failed, 1 skipped'))) {
        throw 'Missing or ambiguous Audio completion.'
    }
    foreach ($marker in @('Audio: Running (device closed)', 'Executive: Audio ready', 'Audio: Test complete after cleanup', 'Audio: Exited', 'Host: Module audio service thread joined')) {
        if (!$Events.Contains($marker)) { throw "Missing Audio lifecycle marker: $marker" }
    }
    if (!(($Events.IndexOf('Executive: Module tests completed: 23 passed') -lt $Events.IndexOf('Executive: Audio load requested')) -and
          ($Events.IndexOf('Executive: Audio load requested') -lt $Events.IndexOf('Audio: Test complete after cleanup')) -and
          ($Events.IndexOf('Audio: Test complete after cleanup') -lt $Events.IndexOf('Executive: retain_raw passed')))) {
        throw 'Incorrect Rendering/Audio/asset ordering.'
    }
    $expectedCases = @(Get-Content -LiteralPath (Join-Path $PSScriptRoot '../texture/flow_cases.json') -Raw | ConvertFrom-Json)
    $actualCases = @([regex]::Matches($Events, '\[rendering:render_prep\].*\[texture_flow_tests\.cpp:\d+\] Rendering: (\w+) passed') |
        ForEach-Object { $_.Groups[1].Value })
    if (($actualCases.Count -ne $expectedCases.Count) -or
        @(Compare-Object ($actualCases | Sort-Object) ($expectedCases | Sort-Object)).Count -ne 0) {
        throw 'Missing, duplicate or unexpected Rendering texture flow cases.'
    }
    $expected = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'host_expected_diagnostics.json') -Raw | ConvertFrom-Json
    foreach ($entry in $expected) {
        $entry.message = $entry.message.Replace('{runtime}', $Runtime.Replace('\', '/'))
    }
    $passes = @([regex]::Matches($Events, '(?m)^\[(\d+)\].*\[(?:executive_execution|texture_flow_tests)\.cpp:\d+\] (?:Executive|Rendering): (\w+) passed\r?$') |
        ForEach-Object { [pscustomobject]@{ Id = [long] $_.Groups[1].Value; Scenario = $_.Groups[2].Value } } |
        Sort-Object Id)
    $seen = @{}
    foreach ($line in ($Events -split '\r?\n')) {
        if ($line -notmatch '\[(assert|error|critical|fatal):') { continue }
        if ($line -notmatch '^\[(\d+)\] \[[^\]]+\] \[error:event\] \[([^:\]]+):\d+\] (.*)$') {
            throw "Unexpected diagnostic: $line"
        }
        $incident = [long] $Matches[1]
        $source = $Matches[2]
        $message = $Matches[3]
        $nextPass = $passes | Where-Object Id -gt $incident | Select-Object -First 1
        $entry = @($expected | Where-Object {
            ($_.scenario -ceq $nextPass.Scenario) -and ($_.source -ceq $source) -and ($_.message -ceq $message)
        })
        if (($entry.Count -ne 1) -or $seen.ContainsKey($nextPass.Scenario)) {
            throw "Unexpected or duplicate diagnostic: $line"
        }
        $seen[$nextPass.Scenario] = $true
    }
    foreach ($entry in $expected) {
        if (!$seen.ContainsKey($entry.scenario)) { throw "Missing expected diagnostic for $($entry.scenario)" }
    }
}
