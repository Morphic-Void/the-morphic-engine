
# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
#
# File:    run_tests.ps1
# Author:  OpenAI Codex
# Date:    20 Sep 26
#
# Build and exercise real DLL lifecycle fixtures against the Host process.

param(
    [ValidateSet('Debug', 'Release')] [string] $Configuration = 'Debug',
    [ValidateSet('x64', 'Win32')] [string] $Platform = 'x64',
    [ValidateRange(1, 4294967295)] [long] $WorkerCount = 2,
    [string] $MSBuild = 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe',
    [switch] $SkipSolutionBuild,
    [switch] $SkipBuild,
    [string[]] $Cases = @()
)

$ErrorActionPreference = 'Stop'
$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$binaryDirectory = Join-Path $repository "build/bin/$Platform/$Configuration"
$suffix = [Guid]::NewGuid().ToString('N').Substring(0, 8)
. (Join-Path $PSScriptRoot '../support/host_environment.ps1')
. (Join-Path $PSScriptRoot '../support/host_diagnostics.ps1')
$runtime = New-HostTestEnvironment -Repository $repository -Name "lifecycle-runtime-$suffix"
$externalRoutingCases = @('tests-routing', 'tests-self-stop', 'tests-client-unload')
if (!$Cases.Count -or @($Cases | Where-Object {
    ($_ -ne 'ai-lifecycle') -and !$_.StartsWith('host1a1-') -and !$_.StartsWith('render-workers-') -and ($_ -notin $externalRoutingCases)
}).Count) {
    New-BundleTestSources -Repository $repository -Runtime $runtime
}

$workerExits = @{
    'render-workers-startup' = 0
    'render-workers-drain' = 0
    'render-workers-child-first' = 0
    'render-workers-late-create' = 0
    'render-workers-pressure' = 0
    'render-workers-failure' = 1
    'render-workers-link-failure' = 1
    'render-workers-independent' = 0
    'render-workers-platform' = 0
}
if (!$SkipBuild) {
    if (!$SkipSolutionBuild) {
        $solutionPlatform = if ($Platform -eq 'Win32') { 'x86' } else { $Platform }
        & $MSBuild (Join-Path $repository 'MorphicEngine.sln') /m "/p:Configuration=$Configuration" "/p:Platform=$solutionPlatform" /v:minimal
        if ($LASTEXITCODE -ne 0) { throw 'Solution build failed.' }
    }
    foreach ($role in @('MissingIdentity', 'MissingExecution', 'RenderingFailure', 'RenderingDisposal', 'Service', 'Passive', 'Executive', 'ExecutiveAlternative', 'WorkerPlatform')) {
        & $MSBuild (Join-Path $repository 'visual_studio/MorphicLifecycleFixture.vcxproj') /m "/p:Configuration=$Configuration" "/p:Platform=$Platform" "/p:SolutionDir=$repository\" "/p:FixtureRole=$role" /v:minimal
        if ($LASTEXITCODE -ne 0) { throw "$role fixture build failed." }
    }
    if (!$Cases.Count -or @($Cases | Where-Object { $workerExits.ContainsKey($_) }).Count) {
        & $MSBuild (Join-Path $repository 'visual_studio/MorphicRenderingWorkersFixture.vcxproj') /m:1 "/p:Configuration=$Configuration" "/p:Platform=$Platform" "/p:SolutionDir=$repository\" /p:BuildProjectReferences=false /p:PreferredToolArchitecture=x64 /v:minimal
        if ($LASTEXITCODE -ne 0) { throw "Rendering worker fixture build failed." }
    }
}

if ($Cases.Count -eq 0) {
    $Cases = @('ai-lifecycle', 'audio-lifecycle', 'bundle', 'bundle-inline', 'bundle-batch-stop', 'bundle-late-reference', 'bundle-replace', 'bundle-shutdown', 'bundle-failures', 'bundle-rendering', 'batch', 'batch-inline', 'batch-exit', 'ordinary', 'dependency', 'disposal', 'disposal-during-save', 'shutdown', 'shutdown-dependency', 'replace', 'replace-dependency', 'replace-missing', 'bootstrap-missing', 'startup-failure', 'replace-startup-failure', 'execution-required', 'render-shutdown', 'render-shutdown-dependency', 'render-replace-dependency', 'render-executive-replace', 'render-drain', 'render-exit-disposal', 'normal-startup', 'normal-unavailable', 'normal-bad-start', 'normal-missing-execution', 'normal-tests-malformed', 'acquire-render-release', 'acquire-render-abandon', 'acquire-render-replace', 'tests-routing', 'tests-self-stop', 'tests-client-unload', 'service-lifecycle', 'service-shutdown', 'service-start-failure',
        'render-workers-startup', 'render-workers-drain', 'render-workers-pressure', 'render-workers-failure', 'render-workers-independent', 'render-workers-platform')
}
if ($Cases -contains 'render-workers-drain') { $Cases += @('render-workers-child-first', 'render-workers-late-create') }
if ($Cases -contains 'render-workers-failure') { $Cases += 'render-workers-link-failure' }
. (Join-Path $PSScriptRoot '../rendering_workers/process_checks.ps1')
if ($Cases -contains 'host1a1-acquisition') { $Cases += 'host1a1-pending-acquisition' }
if ($Cases -contains 'host1a1-failure') { $Cases += @('replace-missing', 'replace-startup-failure') }
. (Join-Path $PSScriptRoot 'inventory_cases.ps1')
foreach ($case in $Cases) {
    if ($case -eq 'ai-lifecycle') {
        python -B (Join-Path $PSScriptRoot 'ai_lifecycle.py') --engine (Join-Path $binaryDirectory 'MorphicEngine.exe') `
            --output-directory (Join-Path $runtime 'development/logical-roots/test-output/ai-lifecycle') --host-workers $WorkerCount
        if ($LASTEXITCODE -ne 0) { throw "AI lifecycle failed ($LASTEXITCODE)." }
        continue
    }
    if ($case -eq 'host1a1-inventory') {
        Test-ModuleInventory -Engine (Join-Path $binaryDirectory 'MorphicEngine.exe') -Runtime $runtime -Workers $WorkerCount
        continue
    }
    if ($case -in @('host1a1-observation', 'host1a1-pressure', 'host1a1-failure')) {
        & (Join-Path $binaryDirectory 'MorphicTests.exe') "--$case"
        if ($LASTEXITCODE -ne 0) { throw "$case controlled Host checks failed ($LASTEXITCODE)." }
    }
    if ($case -eq 'host1a1-failure') {
        & (Join-Path $PSScriptRoot '../host_pump/run_tests.ps1') -Configuration $Configuration -Platform $Platform -MSBuild $MSBuild `
            -WorkerCount $WorkerCount -SkipBuild:$SkipBuild -Cases @('activation-failed', 'deactivate-failed')
        if ($LASTEXITCODE -ne 0) { throw "Native activation and retained destroy refusal checks failed ($LASTEXITCODE)." }
    }
    $tag = "lifecycle-$suffix-$case"
    $normalExecutive = $case.StartsWith('normal-')
    $serviceFailure = $case -in @('normal-unavailable', 'normal-bad-start', 'normal-missing-execution')
    $inventory = Get-Content -Raw (Join-Path $PSScriptRoot 'modules.json') | ConvertFrom-Json
    if ($case -eq 'bootstrap-missing') { $inventory.defaults.executive = 'executive.missing' }
    elseif ($normalExecutive) { $inventory.defaults.executive = 'executive.main' }
    $launchDirectory = $binaryDirectory
    if ($serviceFailure -or ($case -eq 'normal-tests-malformed')) {
        # Isolate missing/failing required services without modifying the built DLLs.
        $launchDirectory = Join-Path $repository "build/lifecycle-$suffix-$case"
        New-Item -ItemType Directory -Path $launchDirectory | Out-Null
        foreach ($file in @('MorphicEngine.exe', 'MorphicExecutive.dll', 'MorphicAudio.dll')) {
            Copy-Item -LiteralPath (Join-Path $binaryDirectory $file) -Destination (Join-Path $launchDirectory $file)
        }
        $fixture = if ($case -eq 'normal-bad-start') { 'MorphicLifecycleRenderingFailure.dll' } elseif ($case -eq 'normal-missing-execution') { 'MorphicLifecycleMissingExecution.dll' } elseif ($case -eq 'normal-tests-malformed') { 'MorphicLifecycleRenderingDisposal.dll' }
        if ($fixture) {
            Copy-Item -LiteralPath (Join-Path $binaryDirectory $fixture) -Destination (Join-Path $launchDirectory $fixture)
            $inventory.defaults.rendering = ($inventory.modules | Where-Object { $_.file.StartsWith(('package:/bin/' + [IO.Path]::GetFileNameWithoutExtension($fixture) + '.')) }).id
        }
    }
    $expectedExit = if ($workerExits.ContainsKey($case)) { $workerExits[$case] } elseif ($serviceFailure -or $case.EndsWith('-missing') -or ($case.EndsWith('-failure') -and ($case -ne 'service-start-failure')) -or ($case -eq 'normal-tests-malformed') -or ($case -eq 'service-start-failure')) { 1 } else { 0 }
    $process = [Diagnostics.Process]::new()
    $process.StartInfo.FileName = Join-Path $launchDirectory 'MorphicEngine.exe'
    $process.StartInfo.WorkingDirectory = $runtime
    $process.StartInfo.UseShellExecute = $false
    $process.StartInfo.CreateNoWindow = $true
    $configFile = Join-Path $runtime "bootstrap-$case.cfg"
    if ($case -eq 'render-workers-platform') {
        $inventory.defaults | Add-Member -NotePropertyName platform -NotePropertyValue 'platform.workers-fixture' -Force
    }
    [IO.File]::WriteAllText((Join-Path $runtime "modules-$case.json"), ($inventory | ConvertTo-Json -Depth 4), [Text.UTF8Encoding]::new($false))
    $configLines = @(
        "module-inventory=modules-$case.json",
        "log-tag=$tag",
        "host-workers=$WorkerCount",
        'log-directory=development/logical-roots/test-logs'
    )
    if ($case -in @('batch', 'batch-exit', 'bundle', 'bundle-batch-stop')) { $configLines += 'batch-runners=1' }
    if ($case -in @('batch-inline', 'bundle-inline')) { $configLines += 'batch-runners=0' }
    [IO.File]::WriteAllLines($configFile, $configLines, [Text.UTF8Encoding]::new($false))
    $process.StartInfo.ArgumentList.Add($configFile)
    $process.StartInfo.Environment['MORPHIC_LIFECYCLE_CASE'] = $case
    try {
        if (!$process.Start()) { throw "Could not start $case." }
        $finished = $process.WaitForExit(30000)
        if (!$finished) {
            $process.Kill()
            $process.WaitForExit()
        }
        if ($workerExits.ContainsKey($case)) {
            [ordered]@{ case = $case; configuration = $Configuration; platform = $Platform; host_workers = $WorkerCount
                pid = $process.Id; exit_code = $process.ExitCode; expected_exit = $expectedExit; timed_out = !$finished
            } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $runtime "$case-process.json") -Encoding utf8
        }
        if (!$finished) { throw "$case timed out." }
        if ($process.ExitCode -ne $expectedExit) { throw "$case returned $($process.ExitCode), expected $expectedExit." }
        $log = Join-Path $runtime "development/logical-roots/test-logs/morphic_debug.$tag.p$($process.Id).log"
        $events = Get-Content -LiteralPath $log -Raw
        $directLog = Join-Path $runtime "development/logical-roots/test-logs/morphic_debug_direct.$tag.p$($process.Id).log"
        $events += Get-Content -LiteralPath $directLog -Raw
        if ($workerExits.ContainsKey($case)) {
            Assert-RenderingWorkerProcess -Case $case -Events $events -Log $log
            Write-Output "$Configuration/$Platform $case passed (exit $($process.ExitCode)): $log"
            continue
        }
        # Compare global event ordinals; concurrent log drains may interleave lines.
        $ordinal = {
            param([string] $text)
            $match = [regex]::Match($events, '\[(\d+)\][^\r\n]*' + [regex]::Escape($text))
            if (!$match.Success) { throw "Missing lifecycle event: $text" }
            return [long] $match.Groups[1].Value
        }
        if ($events -match 'Lifecycle fixture failed|notification failed|\[(critical|fatal):') { throw "$case has unexpected diagnostics: $log" }
        $errors = @($events -split '\r?\n' | Where-Object { $_ -match '\[error:' })
        if ($case -eq 'host1a1-pending-acquisition') {
            foreach ($marker in @('provider entered activation with readiness withheld', 'abandoned acquisition settled once',
                    'Module unloaded on Host worker, mount conditioning')) {
                if ([regex]::Matches($events, $marker).Count -ne 1) { throw "$case missing or repeated $marker in $log" }
            }
        }
        elseif ($case.StartsWith('host1a1-')) {
            if ($case -eq 'host1a1-failure') {
                foreach ($marker in @('provider execution failed after acquisition commitments',
                        'unsubscribed consumer observed failure for committed edge')) {
                    if ([regex]::Matches($events, $marker).Count -ne 1) { throw "$case missing exact failure delivery $marker in $log" }
                }
                $errors = @($errors | Where-Object { $_ -notmatch 'Host: (endpoint failure|requested execution failed)' })
            }
            if ($errors.Count) { throw "$case unexpected failure $log" }
            foreach ($marker in @('before allowing nested dependency', 'consumer acquired Rendering during activation',
                    'executive verified exact conflicts, snapshots and dependency')) {
                if ([regex]::Matches($events, [regex]::Escape($marker)).Count -ne 1) { throw "$case missing or repeated $marker in $log" }
            }
            if (($case -ne 'host1a1-failure') -and ([regex]::Matches($events, '1A.1 stop after explicit preparation').Count -ne 2)) { throw "$case missing preparation outcome in $log" }
            if ($case -eq 'host1a1-preparation') {
                foreach ($marker in @('admitted child finished creation during module preparation',
                        'child-only preparation joined module drain with original token',
                        'mutually dependent child 0 prepared', 'mutually dependent child 1 prepared')) {
                    if ([regex]::Matches($events, $marker).Count -ne 1) { throw "$case missing $marker in $log" }
                }
            }
            if (($case -in @('host1a1-acquisition', 'host1a1-observation')) -and
                ([regex]::Matches($events, 'non-Executive replacement rejected retired Audio instance').Count -ne 1)) {
                throw "$case missing management result from the conditioning module"
            }
            if ($case -eq 'host1a1-pressure' -and !$events.Contains('admitted 66 receipts')) { throw "$case missing pressure boundary" }
        }
        if ($case -in @('normal-bad-start', 'service-start-failure', 'normal-tests-malformed', 'normal-unavailable', 'normal-missing-execution')) {
            $failure = [regex]::Matches($events, '\[error:event\] \[host_endpoints\.cpp:\d+\] Host: endpoint failure module \d+, instance \d+, endpoint (\d+), stage 4')
            if ($failure.Count -ne 1) { throw "$case did not record exactly one common execution failure: $log" }
            $endpoint = $failure[0].Groups[1].Value
            $failedModule = if ($case -eq 'normal-bad-start') { 'rendering' } elseif ($case -eq 'service-start-failure') { 'conditioning_general' } else { 'executive' }
            if ($events -notmatch "Host: Module $failedModule service thread started, endpoint $endpoint(?:\r?\n|$)" -or
                $events -notmatch "Host: Module $failedModule service thread joined, endpoint $endpoint(?:\r?\n|$)" -or
                $events -notmatch "Host: Module $failedModule endpoint retired, endpoint $endpoint(?:\r?\n|$)" -or
                !$events.Contains('Host: Module executive service thread joined') -or
                !$events.Contains('Host: Module executive endpoint retired') -or
                !$events.Contains('Module unloaded on Host worker, mount executive')) {
                throw "$case did not retire the failed service and shut down Executive: $log"
            }
            $errors = @($errors | Where-Object { !$_.Contains($failure[0].Value) })
            # A required service can fail while the Executive is still activating.
            # Host then reports the failed bootstrap after retiring its endpoint.
            if (($failedModule -eq 'executive') -and !$events.Contains('Host: Executive started after asynchronous binding')) {
                $bootstrap = @($errors | Where-Object { $_ -match '\[error:event\] \[host\.cpp:\d+\] Executive module lifecycle failed, status 6$' })
                if (($bootstrap.Count -ne 1) -or
                    ((& $ordinal 'Executive module lifecycle failed, status 6') -le (& $ordinal "Host: Module executive endpoint retired, endpoint $endpoint"))) {
                    throw "$case did not report the failed Executive bootstrap after retirement: $log"
                }
                $errors = @($errors | Where-Object { $_ -ne $bootstrap[0] })
            }
            if ($case -eq 'normal-tests-malformed') {
                if ([regex]::Matches($events, 'Lifecycle rendering: malformed test completion posted').Count -ne 1) {
                    throw "$case did not record exactly one accepted malformed reply: $log"
                }
                $failed = & $ordinal $failure[0].Value
                $destroyed = & $ordinal 'Rendering: Exited'
                $joined = & $ordinal 'Host: Module rendering service thread joined'
                $retired = & $ordinal 'Host: Module rendering endpoint retired'
                $unloaded = & $ordinal 'Module unloaded on Host worker, mount rendering'
                if (($failed -ge $destroyed) -or
                    ($destroyed -ge $joined) -or ($joined -ge $retired) -or ($retired -ge $unloaded)) {
                    throw "$case did not retire Rendering after the intentional Executive failure: $log"
                }
            }
            if ($case -eq 'service-start-failure') {
                $domain = @($errors | Where-Object { $_ -match '\[conditioning_general:simulation\] \[error:event\] \[service_execution\.hpp:\d+\] Lifecycle service: execution failed$' })
                if ($domain.Count -ne 1) { throw "$case did not report exactly one domain failure: $log" }
                $errors = @($errors | Where-Object { $_ -notin $domain })
            }
        }
        if ($case -eq 'bundle-failures') {
            $expectedErrors = @(
                '\[error:event\] \[host_worker_thread\.cpp:\d+\] Bundle slot 0: loaded document adoption failed$',
                '\[error:event\] \[host_worker_thread\.cpp:\d+\] Bundle slot 0: build failed: no non-empty files; selected directory$',
                '\[error:event\] \[host_worker_thread\.cpp:\d+\] Bundle slot 0: build failed: file size query failed; source "development[\\/]logical-roots[\\/]dev-source[\\/]BundleMissing[\\/]Vanished"$'
            )
            if ($errors.Count -ne $expectedErrors.Count) { throw "$case has an unexpected error count: $log" }
            foreach ($pattern in $expectedErrors) {
                if (@($errors | Where-Object { $_ -match $pattern }).Count -ne 1) { throw "$case has a missing or duplicate expected error: $log" }
            }
        }
        elseif ($case -in @('startup-failure', 'replace-startup-failure')) {
            $native = @($errors | Where-Object { $_ -match '\[host_endpoints\.cpp:\d+\] Host: endpoint failure module \d+, instance \d+, endpoint \d+, stage 4$' })
            $lifecycle = @($errors | Where-Object { $_ -match '\[host\.cpp:\d+\] Executive module lifecycle failed, status 6$' })
            if (($errors.Count -ne 2) -or ($native.Count -ne 1) -or ($lifecycle.Count -ne 1)) {
                throw "$case has an unexpected initialization failure diagnostic: $log"
            }
            $failedEndpoint = [regex]::Match($native[0], 'endpoint (\d+), stage 4').Groups[1].Value
            if ($events -notmatch "Host: Module executive service thread joined, endpoint $failedEndpoint(?:\r?\n|$)" -or
                $events -notmatch "Host: Module executive endpoint retired, endpoint $failedEndpoint(?:\r?\n|$)") {
                throw "$case did not join and retire the failed Executive endpoint: $log"
            }
        }
        elseif ($case -in @('normal-bad-start', 'service-start-failure')) {
            if ($errors.Count -ne 0) { throw "$case has unexpected errors after its native initialization failure: $log" }
        }
        elseif ($serviceFailure) {
            if (($errors.Count -ne 1) -or ($errors[0] -notmatch '\[error:event\] \[executive_execution\.cpp:\d+\] Executive: module_startup failed: module unavailable or invalid load reply \(scenario slot 0, filesystem step 0, bundle step 0\)$')) {
                throw "$case has an unexpected service failure diagnostic: $log"
            }
        }
        elseif ($case -eq 'normal-tests-malformed') {
            if (($errors.Count -ne 1) -or ($errors[0] -notmatch '\[error:event\] \[executive_execution\.cpp:\d+\] Executive: module_tests failed: module tests \(scenario slot 1, filesystem step 0, bundle step 0\)$')) {
                throw "Malformed test completion did not report the expected generic failure: $log"
            }
        }
        elseif (($expectedExit -eq 1) -and ($case -ne 'host1a1-failure')) {
            $status = if ($serviceFailure -or $case.EndsWith('-missing')) { 5 } else { 6 }
            $pattern = '\[error:event\] \[host\.cpp:\d+\] Executive module lifecycle failed, status ' + $status + '$'
            if (($errors.Count -ne 1) -or ($errors[0] -notmatch $pattern)) {
                throw "$case has an unexpected lifecycle failure diagnostic: $log"
            }
        }
        elseif ($case -in @('normal-startup', 'replace', 'replace-dependency', 'render-executive-replace')) {
            # Lifecycle assertion expectations are checked separately below.
            Assert-HostDiagnostics -Events ($events -replace '(?m)^.*\[assert:.*(?:\r?\n|$)', '') -Runtime $runtime
        }
        elseif ($errors.Count -ne 0) { throw "$case has unexpected errors: $log" }
        if ($case -in @('replace-missing', 'replace-startup-failure')) {
            $outgoing = [regex]::Match($events, 'Host: Module executive service thread started, endpoint (\d+)')
            if (!$outgoing.Success -or ([regex]::Matches($events, ('undeliverable module result endpoint ' + $outgoing.Groups[1].Value + ' correlation 100\b')).Count -ne 1)) {
                throw "$case failed to settle the outgoing Executive's self-replacement exactly once"
            }
        }
        $assertions = [regex]::Matches($events, '\[assert:').Count
        $dependencyCleanup = $case -in @('dependency', 'shutdown-dependency', 'replace-dependency', 'render-shutdown-dependency', 'render-replace-dependency', 'render-drain', 'service-lifecycle')
        $expectedAssertions = if ($dependencyCleanup -or ($case -eq 'bundle-late-reference')) { 1 } else { 0 }
        if ($assertions -ne $expectedAssertions) { throw "$case has $assertions assertion logs, expected $expectedAssertions." }
        if ($dependencyCleanup) {
            $cleanup = $events.IndexOf('Host: disposing retained assets dependent on module mount')
            if ($cleanup -lt 0) { throw "$case has no dependency cleanup diagnostic." }
            $unload = $events.IndexOf('Module unloaded', $cleanup)
            if ($unload -lt $cleanup) { throw "$case did not dispose dependencies before unload." }
            if (($case -notin @('dependency', 'render-replace-dependency', 'render-drain', 'service-lifecycle')) -and ($events.IndexOf("Lifecycle fixture: $case passed") -gt $cleanup)) { throw "$case disposed assets before the outgoing Executive finished." }
        }
        if (($expectedExit -eq 1) -and !$serviceFailure -and ($case -notin @('normal-tests-malformed', 'service-start-failure', 'host1a1-failure')) -and !$events.Contains('Executive module lifecycle failed')) { throw "$case has no lifecycle failure diagnostic." }
        if (!$case.StartsWith('host1a1-') -and !$normalExecutive -and ($case -ne 'bootstrap-missing') -and ($case -ne 'startup-failure')) {
            if (!$events.Contains("Lifecycle fixture: $case passed") -or
                (($case -ne 'service-start-failure') -and !$events.Contains('Executive reached stop after self-transition admission'))) {
                throw "$case fixture did not complete."
            }
        }
        if (($case -eq 'ordinary') -and ([regex]::Matches($events, 'Lifecycle fixture: operation \d+ passed').Count -ne 9)) { throw 'Ordinary notification checks incomplete.' }
        if ($case -eq 'batch-inline' -and !$events.Contains('Lifecycle fixture: batch queued 0 inline 16')) {
            throw 'Inline batch fallback did not complete all items.'
        }
        if ($case -in @('bundle', 'bundle-inline')) {
            $route = if (($case -eq 'bundle-inline') -or $events.Contains('Host: Batch runners 0')) { 'inline' } else { 'queued' }
            if (!$events.Contains("Bundle fixture: batch borrow $route survived closure") -or
                !$events.Contains('Bundle fixture: persistence, refresh, cache and root reuse passed')) { throw "$case acceptance incomplete." }
            $saved = [IO.File]::ReadAllBytes((Join-Path $runtime 'development/logical-roots/test-output/bundle-subfile.bin'))
            if (($saved.Length -ne 128) -or @($saved | Where-Object { $_ -ne 0x5a }).Count) { throw 'Closed bundle sub-file save was corrupted.' }
        }
        $bundleBatchSkipped = ($case -eq 'bundle-batch-stop') -and ($events -match 'Host: Batch runners 0(?:\r?\n|$)')
        if ($case -eq 'bundle-batch-stop') {
            $skipCount = [regex]::Matches($events, 'Bundle fixture: batch stop skipped without runners').Count
            if ($skipCount -ne [int]$bundleBatchSkipped) { throw 'Bundle batch-stop skip does not match effective runner availability.' }
            if ($bundleBatchSkipped) {
                foreach ($marker in @('Host: Module executive service thread joined', 'Host: Module executive endpoint retired',
                    'Module unloaded on Host worker, mount executive')) {
                    if ([regex]::Matches($events, [regex]::Escape($marker)).Count -ne 1) { throw "Skipped bundle batch-stop did not complete teardown: $marker" }
                }
                if ($events.Contains('Worker bundle build request') -or $events.Contains('Bundle fixture: requesting stop with active batch borrow after closure')) {
                    throw 'Skipped bundle batch-stop unexpectedly started its workload.'
                }
            }
        }
        if ($case.StartsWith('bundle') -and !$bundleBatchSkipped -and !$events.Contains('Bundle fixture: Executive allocation baseline restored')) {
            throw "$case did not restore its allocation attribution baseline."
        }
        if (($case -eq 'bundle-batch-stop') -and !$bundleBatchSkipped) {
            $requested = & $ordinal 'Bundle fixture: requesting stop with active batch borrow after closure'
            $settled = & $ordinal 'Bundle fixture: stopped batch borrow retired'
            $joined = & $ordinal 'Host: Module executive service thread joined'
            $retired = & $ordinal 'Host: Module executive endpoint retired'
            if (($settled -le $requested) -or ($joined -le $settled) -or ($retired -le $joined)) {
                throw 'Bundle shutdown did not retain the active batch item and bytes through completion consumption.'
            }
        }
        if (($Configuration -eq 'Debug') -and $case.StartsWith('bundle') -and !$bundleBatchSkipped) {
            $builds = [regex]::Matches($events, '\[executable:([^]]+)\].*Worker bundle build request')
            if (($builds.Count -eq 0) -or @($builds | Where-Object { $_.Groups[1].Value -ne 'bg_file_io' }).Count) {
                throw "$case did not build exclusively on the I/O worker."
            }
            if ($events -notmatch 'Host: Background workers (\d+), dedicated conditioning workers (\d+)') {
                throw "$case has no worker configuration diagnostic."
            }
            $expectedPreparation = if ([int]$Matches[2] -eq 0) { 'bg_file_io' } else { 'bg_conditioning' }
            $preparations = [regex]::Matches($events, '\[executable:([^]]+)\].*Worker bundle prepare request')
            if (($preparations.Count -eq 0) -or @($preparations | Where-Object { $_.Groups[1].Value -ne $expectedPreparation }).Count) {
                throw "$case did not prepare exclusively on $expectedPreparation."
            }
        }
        if (($case -eq 'bundle-replace') -and
            (!$events.Contains('Lifecycle fixture: bundle-resume passed') -or
                !$events.Contains('Bundle fixture: replacement released old storage without inheriting its notification'))) {
            throw 'Bundle replacement or notification retirement incomplete.'
        }
        if (($case -eq 'bundle-late-reference') -and !$events.Contains('outstanding complete-view records')) {
            throw 'Missing complete-view convention diagnostic.'
        }
        if ($case -eq 'bundle-failures') {
            if ($events -notmatch 'Bundle slot \d+: build failed: no non-empty files; selected directory') {
                throw 'Missing readable empty-selection build diagnostic.'
            }
            if ($events -notmatch 'Bundle slot \d+: build failed: file size query failed; source "[^"\r\n]*[\\/]BundleMissing[\\/]Vanished"') {
                throw 'Missing readable build failure and original-cased source path.'
            }
        }
        if ($case -eq 'bundle-rendering') {
            $owned = & $ordinal 'Bundle fixture: Rendering owns loaded bundle'
            $baseline = & $ordinal 'Bundle fixture: Rendering allocation baseline restored'
            $destroyed = & $ordinal 'Rendering: Exited'
            $joined = & $ordinal 'Host: Module rendering service thread joined'
            $retired = & $ordinal 'Host: Module rendering endpoint retired'
            $unloaded = & $ordinal 'Module unloaded on Host worker, mount rendering'
            $released = & $ordinal 'Bundle fixture: Rendering ownership and post-join sub-file release passed'
            if (($baseline -le $owned) -or ($destroyed -le $baseline) -or ($joined -le $destroyed) -or
                ($retired -le $joined) -or ($unloaded -le $retired) -or ($released -le $unloaded)) {
                throw 'Rendering bundle ownership and notification retirement incomplete.'
            }
            $saved = [IO.File]::ReadAllBytes((Join-Path $runtime 'development/logical-roots/test-output/bundle-rendering-survivor.bin'))
            if (($saved.Length -ne 128) -or @($saved | Where-Object { $_ -ne 0x5a }).Count) { throw 'Rendering bundle sub-file was corrupted after join.' }
        }
        if ($case -eq 'batch') {
            $expectedBatch = if ($events.Contains('Host: Batch runners 0')) { 'batch queued 0 inline 16' } else { 'batch queued 16 inline 0' }
            if (!$events.Contains("Lifecycle fixture: $expectedBatch")) { throw 'Batch runner completions or DLL context failed.' }
            if (!$events.Contains('Host: Batch runners 0') -and
                $events -notmatch '\[executive:batch_runner_00\].*Lifecycle fixture: batch item executed') {
                throw 'Batch debug attribution did not identify the executing module and runner.'
            }
        }
        if ($case -eq 'batch-exit') {
            $expectedBatchExit = if ($events.Contains('Host: Batch runners 0')) {
                'Lifecycle fixture: batch exit skipped without runners'
            } else {
                'Lifecycle fixture: batch exit drained one executed and seven discarded'
            }
            if (!$events.Contains($expectedBatchExit)) { throw 'Batch exit did not drain terminal responses.' }
        }
        if (($case -in @('dependency', 'disposal', 'disposal-during-save')) -and !$events.Contains('Lifecycle fixture: operation 2 passed')) { throw 'Asset disposal check incomplete.' }
        if (($case -in @('replace', 'replace-dependency', 'render-executive-replace')) -and !$events.Contains('Asset acceptance: 50 sequential and 32 concurrent operations passed')) { throw 'Replacement Executive did not complete its acceptance flow.' }
        if ($case -in @('disposal-during-save', 'render-drain')) {
            $saved = [IO.File]::ReadAllBytes((Join-Path $runtime 'development/logical-roots/test-output/lifecycle-disposal.bin'))
            if (($saved.Length -ne 16) -or @($saved | Where-Object { $_ -ne 0x5a }).Count) { throw 'Disposal corrupted the saved asset.' }
        }
        if ($case -in @('disposal-during-save', 'render-drain', 'render-exit-disposal')) {
            if ([regex]::Matches($events, 'Lifecycle fixture: 32 saves and ordered teardown completed').Count -ne 1) {
                throw "$case did not consume all accepted save results before completing teardown."
            }
        }
        if ($normalExecutive) {
            $requested = $events.IndexOf('Executive: Rendering load requested')
            $acknowledged = $events.IndexOf('Executive: Rendering load acknowledged')
            $ready = $events.IndexOf('Executive: Rendering ready')
            if (($requested -lt 0) -or ($acknowledged -lt $requested)) { throw "$case did not acknowledge the Executive's rendering request." }
            if ($serviceFailure) {
                if (($ready -ge 0) -or $events.Contains('Asset acceptance:') -or $events.Contains('Executive: retain_raw passed') -or
                    (($case -ne 'normal-bad-start') -and !$events.Contains('module unavailable or invalid load reply'))) { throw "$case did not stop cleanly before asset acceptance." }
            }
            elseif ($case -eq 'normal-tests-malformed') {
                if (($ready -lt $acknowledged) -or !$events.Contains('Lifecycle rendering: malformed test completion posted') -or
                    $events.Contains('Asset acceptance:') -or $events.Contains('Executive: Module tests completed:')) {
                    throw 'Malformed test completion was accepted or did not reach the Executive.'
                }
            }
            elseif (($ready -lt $acknowledged) -or ($events.IndexOf('Executive: retain_raw passed') -lt $ready) -or
                !$events.Contains('Asset acceptance: 50 sequential and 32 concurrent operations passed')) {
                throw "$case did not wait for rendering readiness before asset acceptance."
            }
        }
        $starts = [regex]::Matches($events, 'Host: Module rendering service thread started').Count
        $joins = [regex]::Matches($events, 'Host: Module rendering service thread joined').Count
        if ($case -in @('tests-routing', 'tests-self-stop', 'tests-client-unload')) {
            $completionMarker = if ($case -eq 'tests-routing') { 'Lifecycle tests: Executive terminal completion passed' } else { 'Lifecycle tests: pending conversation cancelled on stop or closing' }
            $completion = $events.IndexOf($completionMarker)
            $cleanup = $events.IndexOf('Lifecycle tests: caller acquisition and disposal drained')
            $joined = $events.IndexOf('Host: Module rendering service thread joined')
            if (($starts -ne 1) -or
                !$events.Contains('Lifecycle tests: Executive destination and correlation checks passed') -or
                ($completion -lt 0) -or ($cleanup -lt $completion) -or ($joined -lt $cleanup)) {
                throw 'Direct module conversation or shutdown disposal checks incomplete.'
            }
            if (($case -eq 'tests-client-unload') -and
                !$events.Contains('Lifecycle tests: caller unload waited for cancellation and cleanup')) {
                throw 'The caller unload did not wait for cancellation and dependent cleanup.'
            }
            $settled = & $ordinal 'Lifecycle tests: caller acquisition and disposal drained'
            foreach ($module in @('executive', 'rendering')) {
                $joinedOrdinal = & $ordinal "Host: Module $module service thread joined"
                $retiredOrdinal = & $ordinal "Host: Module $module endpoint retired"
                if (($joinedOrdinal -le $settled) -or ($retiredOrdinal -le $joinedOrdinal)) {
                    throw "$case retired $module before dependent conversation cleanup."
                }
            }
        }
        if ($case.StartsWith('acquire-render-') -and (($starts -ne 1) -or
            !$events.Contains('Lifecycle rendering: acquired bytes survive exit request'))) {
            throw 'Acquisition storage did not survive the Rendering exit request.'
        }
        if ($case.StartsWith('acquire-render-') -and ($Configuration -eq 'Debug')) {
            $disposed = & $ordinal 'Host asset disposal completed at client slot 202'
            $destroyed = & $ordinal 'Rendering: Exited'
            $joined = & $ordinal 'Host: Module rendering service thread joined'
            $retired = & $ordinal 'Host: Module rendering endpoint retired'
            $unloaded = & $ordinal 'Module unloaded on Host worker, mount rendering'
            if (($retired -le $disposed) -or ($retired -le $joined) -or ($joined -le $destroyed) -or ($unloaded -le $retired)) {
                throw 'Rendering disposal/native lifetime did not settle before retirement and unload.'
            }
            if ($case -eq 'acquire-render-release') {
                if ($destroyed -le $disposed) { throw 'Explicit acquisition release destroyed state before disposal completion.' }
            } else {
                $relinquished = & $ordinal 'Lifecycle rendering: abandoned acquisition view relinquished after disposal acceptance'
                if (($relinquished -ge $destroyed) -or ($disposed -le $destroyed) -or
                    $events.Contains('Lifecycle service: acquisition and disposal drained')) {
                    throw 'Abandoned acquisition confused domain completion with Host disposal proof.'
                }
            }
        }
        if ($case -eq 'acquire-render-replace') {
            # The replacement must request shutdown before Rendering observes exit.
            # Their completion messages can arrive in either order.
            $shutdownRequested = $events.IndexOf('Lifecycle fixture: requesting shutdown')
            if (($shutdownRequested -lt 0) -or
                !$events.Contains('Lifecycle fixture: shutdown passed') -or
                ($events.IndexOf('Lifecycle rendering: acquired bytes survive exit request') -lt $shutdownRequested)) {
                throw 'Rendering acquisition did not survive Executive replacement.'
            }
        }
        if (($case -eq 'normal-startup') -and ($starts -ne 2)) { throw 'Normal Executive did not start both Rendering workers.' }
        if (($case -eq 'normal-bad-start') -and ($starts -ne 1)) { throw 'Failed renderer did not enter exactly one native execution.' }
        if ((($serviceFailure -and ($case -ne 'normal-bad-start')) -or ($case -in @('shutdown', 'shutdown-dependency'))) -and ($starts -ne 0)) { throw "$case unexpectedly started a renderer." }
        if ($starts -ne $joins) { throw "$case left a rendering thread unjoined." }
        if ($case -eq 'render-executive-replace') {
            if (($starts -ne 2) -or ($events -notmatch '\[rendering:render_prep\][^\r\n]*Rendering worker started instance \d+ endpoint ([1-9]\d*) native \d+')) {
                throw 'Expected both Rendering endpoints before Executive replacement.'
            }
            $renderer = $Matches[1]
            if ($events -notmatch "(?m)Host: Module rendering service thread joined, endpoint $renderer\r?$") {
                throw "Rendering endpoint $renderer did not join."
            }
            $started = & $ordinal "Host: Module rendering service thread started, endpoint $renderer"
            $originalReady = & $ordinal 'Lifecycle fixture: operation 1 passed'
            $replacing = & $ordinal 'Lifecycle fixture: Executive reached stop after self-transition admission'
            $requested = & $ordinal 'Executive: Rendering load requested'
            $acknowledged = & $ordinal 'Executive: Rendering load acknowledged'
            $ready = & $ordinal 'Executive: Rendering ready'
            $served = & $ordinal 'Rendering: encode_texture_ldr passed'
            $accepted = & $ordinal 'Asset acceptance: 50 sequential and 32 concurrent operations passed'
            $joined = & $ordinal "Host: Module rendering service thread joined, endpoint $renderer"
            if (($started -ge $originalReady) -or ($originalReady -ge $replacing) -or ($replacing -ge $requested) -or
                ($requested -ge $acknowledged) -or ($acknowledged -ge $ready) -or ($ready -ge $served) -or
                ($served -ge $accepted) -or ($accepted -ge $joined)) {
                throw "Rendering endpoint $renderer did not survive and serve the replacement Executive through acceptance."
            }
        }
        if (($case -in @('ordinary', 'dependency', 'disposal', 'disposal-during-save', 'render-shutdown', 'render-shutdown-dependency', 'render-replace-dependency', 'render-executive-replace', 'render-drain', 'render-exit-disposal')) -and ($starts -eq 0)) {
            throw "$case did not start the real rendering thread."
        }
        if (($case -eq 'execution-required') -and ([regex]::Matches($events, 'Lifecycle fixture: operation \d+ passed').Count -ne 1)) {
            throw 'Rendering failure checks incomplete.'
        }
        if ($case -eq 'render-exit-disposal') {
            if (!$events.Contains('Lifecycle rendering: final disposals posted')) { throw 'Rendering exit requests were not posted.' }
            $saved = [IO.File]::ReadAllBytes((Join-Path $runtime 'development/logical-roots/test-output/lifecycle-disposal.bin'))
            if (($saved.Length -ne 1048576) -or @($saved | Where-Object { $_ -ne 0x5a }).Count) { throw 'Rendering exit disposal corrupted an accepted save.' }
            if ($Configuration -eq 'Debug') {
                $completed = & $ordinal 'Host asset disposal completed at client slot 600'
                $finalCompleted = & $ordinal 'Host asset disposal completed at client slot 601'
                $destroyed = & $ordinal 'Rendering: Exited'
                $joined = & $ordinal 'Host: Module rendering service thread joined'
                $retired = & $ordinal 'Host: Module rendering endpoint retired'
                $unloaded = & $ordinal 'Module unloaded on Host worker, mount rendering'
                # Saves can legally finish before the renderer posts disposal.
                # When deferral occurs, require its completion ordering too.
                if ($events.Contains('Host asset disposal deferred for accepted borrowers at client slot 600') -and
                    ($completed -le (& $ordinal 'Host asset disposal deferred for accepted borrowers at client slot 600'))) {
                    throw 'Deferred Rendering disposal completed out of order.'
                }
                if (($retired -le $completed) -or ($retired -le $finalCompleted) -or ($joined -le $destroyed) -or
                    ($retired -le $joined) -or ($unloaded -le $retired)) {
                    throw 'Rendering disposal did not complete before endpoint retirement.'
                }
            }
        }
        if ($case -in @('service-lifecycle', 'service-shutdown')) {
            $expectedServices = if ($case -eq 'service-lifecycle') { 2 } else { 1 }
            $serviceStarts = [regex]::Matches($events, 'Host: Module conditioning_general service thread started').Count
            $serviceJoins = [regex]::Matches($events, 'Host: Module conditioning_general service thread joined').Count
            $serviceCleanup = [regex]::Matches($events, 'Lifecycle service: acquisition and disposal drained').Count
            if (($starts -ne 2) -or ($serviceStarts -ne $expectedServices) -or
                ($serviceJoins -ne $serviceStarts) -or ($serviceCleanup -ne $serviceStarts)) {
                throw 'Concurrent service lifecycle or acquisition cleanup incomplete.'
            }
            $cleanups = 0
            $joinedServices = 0
            foreach ($line in ($events -split "`n")) {
                if ($line.Contains('Lifecycle service: acquisition and disposal drained')) { ++$cleanups }
                if ($line.Contains('Host: Module conditioning_general service thread joined')) {
                    if (++$joinedServices -gt $cleanups) { throw 'Service joined before acquisition cleanup.' }
                }
            }
        }
        if ($case -eq 'audio-lifecycle') {
            $audioCompletions = [regex]::Matches($events, 'Audio: Test complete after cleanup').Count
            $audioUnload = $events.IndexOf('Module unloaded on Host worker, mount audio')
            if ($audioCompletions -lt 2 -or $audioCompletions -gt 3 -or
                !$events.Contains('Audio lifecycle: repeated test completed before unload') -or
                $events.IndexOf('Audio lifecycle: cancellation and unload completed') -lt $audioUnload -or
                [regex]::Matches($events, 'Host: Module audio service thread joined').Count -ne 1 -or
                $audioUnload -lt 0 -or $events.IndexOf('Audio lifecycle: repeated test completed before unload') -gt $audioUnload) {
                throw 'Audio repeat/unload lifecycle incomplete.'
            }
        }
        # The two real workers may join in either order. Only the RenderPrep
        # endpoint owns the codec and must shut it down before its own join.
        $prepEndpoints = @{}
        foreach ($match in [regex]::Matches($events, '\[rendering:render_prep\][^\r\n]*Rendering worker participation instance \d+ endpoint (\d+) status 0')) {
            $prepEndpoints[$match.Groups[1].Value] = $true
        }
        $running = $false
        $exited = $false
        foreach ($line in ($events -split "`n")) {
            if ($line.Contains('Rendering Basis: initialization succeeded') -or $line.Contains('Rendering: Running')) {
                if ($line -notmatch '\[rendering:render_prep\]') { throw "$case used an unexpected rendering identity." }
                if ($running) { throw "$case started overlapping rendering threads." }
                $running = $true
                $exited = $false
            }
            if ($line.Contains('Rendering Basis: shut down') -or $line.Contains('Rendering: Exited')) {
                if ($line -notmatch '\[rendering:render_prep\]') { throw "$case cleaned up Rendering on an unexpected identity." }
                $exited = $true
            }
            if (($line -match 'Host: Module rendering service thread joined, endpoint (\d+)') -and
                (!$prepEndpoints.Count -or $prepEndpoints.ContainsKey($Matches[1]))) {
                if (($case -ne 'normal-bad-start') -and (!$running -or !$exited)) { throw "$case joined before the rendering exit path completed." }
                $running = $false
            }
            if ($line.Contains('Module unloaded on Host worker, mount rendering') -and $running) {
                throw "$case unloaded a live rendering DLL."
            }
            if (($case -in @('dependency', 'render-shutdown-dependency', 'render-replace-dependency', 'render-drain')) -and $line.Contains('Host: disposing retained assets dependent on module mount') -and $running) {
                throw "$case disposed dependencies before joining rendering."
            }
            if (($line -match 'Module (loaded|unloaded)') -and ($line -notmatch '\[executable:bg_file_io\]')) { throw "Module operation ran outside the I/O worker: $line" }
        }
        if ($bundleBatchSkipped) { Write-Output "$Configuration/$Platform $case skipped (no batch runners; teardown passed): $log" }
        else { Write-Output "$Configuration/$Platform $case passed (exit $($process.ExitCode)): $log" }
    }
    finally {
        $process.Dispose()
        Remove-Item -LiteralPath $configFile
    }
}
