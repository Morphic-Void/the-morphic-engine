# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

function Assert-RenderingWorkerProcess {
    param([string] $Case, [string] $Events, [string] $Log)
    $rows = @($Events -split '\r?\n' | Where-Object { $_ -match '^\[(\d+)\]' } |
        Sort-Object { [long]([regex]::Match($_, '^\[(\d+)\]').Groups[1].Value) })
    $ordered = $rows -join "`n"
    $fail = { param([string] $reason) throw "$Case $reason in $Log" }
    $find = {
        param([string] $pattern)
        $m = [regex]::Match($ordered, "(?m)^\[(\d+)\][^\r\n]*$pattern")
        if (!$m.Success) { & $fail "missing $pattern" }
        return [long]$m.Groups[1].Value
    }
    $errors = @($rows | Where-Object { $_ -match '\[(error|assert|fatal|critical):' })
    $negative = $Case -in @('render-workers-failure', 'render-workers-link-failure')
    if ($negative) {
        $allowed = 'Rendering (worker|coordinator) failure instance|Host: (endpoint failure|requested execution failed|module coordinator failed)|Executive module lifecycle failed'
        if (@($errors | Where-Object { $_ -notmatch $allowed }).Count -or !$errors.Count) { & $fail 'unexpected failure diagnostics' }
        $reason = if ($Case -eq 'render-workers-failure') { 'Rendering' } else { 'link' }
        $injection = [regex]::Matches($ordered, "Worker fixture required $reason unavailable endpoint (\d+)")
        if ($injection.Count -ne 1) { & $fail 'missing or repeated injected failure' }
        $id = $injection[0].Groups[1].Value
        $event = if ($reason -eq 'Rendering') { 0 } else { 7 }
        $null = & $find "Rendering worker failure instance \d+ endpoint $id token \d+ event $event slot -1"
        if ($ordered -notmatch 'Host: (endpoint failure|module coordinator failed|requested execution failed)') { & $fail 'missing Host failure' }
    } elseif ($errors.Count) {
        & $fail "unexpected diagnostics $($errors -join ' / ')"
    }
    $expected = if ($Case -in @('render-workers-startup', 'render-workers-platform')) { 2 } else { 1 }
    $connected = [regex]::Matches($ordered, 'Rendering workers connected instance (\d+) coordinator (\d+) RenderPrep (\d+) Rendering (\d+) token (\d+)')
    $late = $Case -eq 'render-workers-late-create'
    $readyCount = if ($late) { 0 } else { $expected }
    if (!$negative -and ($connected.Count -ne $readyCount)) { & $fail 'wrong number of ready module activations' }
    $started = [regex]::Matches($ordered, '\[rendering:(render_prep|rendering)\][^\n]*Rendering worker started instance (\d+) endpoint (\d+) native (\d+)')
    if ($started.Count -ne (2 * $expected)) { & $fail 'wrong number of native workers' }
    $endpoints = @{}
    foreach ($start in $started) {
        $instance = $start.Groups[2].Value
        $endpoint = $start.Groups[3].Value
        $native = $start.Groups[4].Value
        if ($endpoints.ContainsKey($endpoint) -or !$native -or $native -eq '0') { & $fail 'invalid or reused endpoint' }
        $endpoints[$endpoint] = $native
        $destruction = & $find "Rendering worker destroyed instance $instance endpoint $endpoint native $native outstanding 0"
        $joined = & $find "Host: Module rendering service thread joined, endpoint $endpoint\b"
        $retired = & $find "Host: Module rendering endpoint retired, endpoint $endpoint\b"
        if (($joined -le $destruction) -or ($retired -le $joined)) { & $fail 'incorrect destruction, join or retirement order' }
    }
    $tokens = @{}
    foreach ($activation in $connected) {
        $instance = $activation.Groups[1].Value
        $coordinator = $activation.Groups[2].Value
        $prep = $activation.Groups[3].Value
        $renderer = $activation.Groups[4].Value
        $token = $activation.Groups[5].Value
        if (($endpoints[$prep] -eq $endpoints[$renderer]) -or $tokens.ContainsKey($token)) { & $fail 'worker or connection identity reused' }
        $tokens[$token] = $true
        $ready = & $find "\[rendering:host\].*Rendering workers connected instance $instance coordinator $coordinator "
        if ($Case -eq 'render-workers-platform') {
            foreach ($id in @($prep, $renderer)) {
                if ((& $find "Worker fixture first Platform use instance $instance endpoint $id\b") -le $ready) { & $fail 'Platform use before worker readiness' }
            }
        }
        $lastPrepared = 0L
        foreach ($id in @($prep, $renderer)) {
            $peer = if ($id -eq $prep) { $renderer } else { $prep }
            $participated = & $find "Rendering worker participation instance $instance endpoint $id status 0"
            $active = & $find "Rendering worker active instance $instance endpoint $id peer $peer token $token POD admission 1\b"
            if (($active -le $participated) -or ($ready -le $active)) { & $fail 'module ready before worker activation' }
            if (!$negative) {
                foreach ($markerEvent in @('published', 'consumed')) {
                    if ([regex]::Matches($ordered, "Rendering worker $markerEvent RequestsClosed endpoint $id token $token\b").Count -ne 1) { & $fail 'missing or duplicate marker' }
                }
                $prepared = & $find "Rendering worker prepared endpoint $id token \d+ aggregate \d+ status 0"
                $local = & $find "Rendering worker locally prepared endpoint $id token $token preparation \d+ outstanding 0"
                if ($prepared -le $local) { & $fail 'preparation outcome preceded local drain' }
                $lastPrepared = [Math]::Max($lastPrepared, $prepared)
            }
        }
        if (!$negative) {
            foreach ($id in @($prep, $renderer)) {
                if ((& $find "Rendering worker stop endpoint $id token $token ") -le $lastPrepared) { & $fail 'stopped before pair preparation' }
            }
        }
    }
    if (($Case -ne 'render-workers-platform') -and ($ordered -match 'Host: Module platform execution activated|Module unloaded on Host worker, mount platform|Worker Platform acquire outcome')) {
        & $fail 'unexpected Platform startup'
    }
    if ($late) {
        $held = & $find 'Worker fixture holding admitted creation endpoint'
        $release = & $find 'Worker fixture releasing late creation during prepare token'
        $returned = & $find 'Worker fixture returning late creation endpoint'
        if (($release -le $held) -or ($returned -le $release) -or ($ordered -match 'published RequestsClosed')) { & $fail 'late creation escaped preparation' }
        $bothPrepared = 0L
        foreach ($id in $endpoints.Keys) {
            $local = & $find "Rendering worker locally prepared endpoint $id token 0 preparation [1-9]\d* outstanding 0"
            $outcome = & $find "Rendering worker prepared endpoint $id token [1-9]\d* aggregate [1-9]\d* status 0"
            if ($local -ge $outcome) { & $fail 'prepared outcome preceded local preparation' }
            $bothPrepared = [Math]::Max($bothPrepared, $outcome)
        }
        foreach ($id in $endpoints.Keys) {
            if ((& $find "Rendering worker stop endpoint $id token 0 preparation [1-9]\d*") -le $bothPrepared) { & $fail 'stopped before late membership prepared' }
        }
    }
    if ($Case -eq 'render-workers-child-first') {
        $held = & $find 'Worker fixture holding admitted result endpoint'
        $prepared = & $find '\[rendering:render_prep\].*Rendering worker locally prepared endpoint'
        $pending = & $find 'Worker fixture receiver pending with held result endpoint'
        $delivered = & $find 'Worker fixture delivering held result endpoint'
        $consumed = & $find 'Worker fixture consumed held result endpoint'
        $other = & $find '\[rendering:rendering\].*Rendering worker locally prepared endpoint'
        if (($pending -le $held) -or ($delivered -le $pending) -or ($delivered -le $prepared) -or ($consumed -le $delivered) -or ($other -le $delivered)) { & $fail 'held result or pair preparation order' }
    }
    if ($Case -in @('render-workers-drain', 'render-workers-child-first', 'render-workers-pressure')) {
        if (([regex]::Matches($ordered, 'Worker fixture admitted eight, ninth busy').Count -ne 2) -or
            ([regex]::Matches($ordered, 'Worker fixture settled endpoint \d+ token \d+ results 8 failed 0 outstanding 0').Count -ne 2)) {
            & $fail 'incomplete bidirectional operation settlement'
        }
    }
    if ($Case -eq 'render-workers-independent') {
        $hold = & $find '\[rendering:render_prep\].*Worker fixture RenderPrep hold'
        $progress = & $find '\[rendering:rendering\].*Worker fixture Rendering completed value'
        $release = & $find '\[rendering:render_prep\].*Worker fixture RenderPrep released'
        $shader = & $find '\[rendering:render_prep\].*RenderPrep fixture pixel shader compiled'
        if (($shader -ge $hold) -or ($hold -ge $progress) -or ($progress -ge $release)) { & $fail 'independent progress order' }
    }
    if ($Case -eq 'render-workers-platform') {
        $acquisitions = [regex]::Matches($ordered, 'Worker fixture acquired Platform endpoint (\d+) provider (\d+) dependency (\d+) available 1')
        if (($acquisitions.Count -ne 4) -or ([regex]::Matches($ordered, 'Worker Platform fixture ready instance').Count -ne 1)) {
            & $fail 'incorrect Platform first-use or ready-provider reuse'
        }
        $providers = @($acquisitions | ForEach-Object { $_.Groups[2].Value } | Select-Object -Unique)
        if ($providers.Count -ne 1) { & $fail 'workers acquired different Platform instances' }
        foreach ($activation in $connected) {
            $pair = @($acquisitions | Where-Object { $_.Groups[1].Value -in @($activation.Groups[3].Value, $activation.Groups[4].Value) })
            if (($pair.Count -ne 2) -or ($pair[0].Groups[3].Value -ne $pair[1].Groups[3].Value)) { & $fail 'workers did not join one module edge' }
        }
        $platform = & $find 'Worker Platform fixture preparing instance'
        foreach ($id in $endpoints.Keys) {
            if ($platform -le (& $find "Host: Module rendering endpoint retired, endpoint $id\b")) { & $fail 'Platform prepared before Rendering retirement' }
        }
    }
}
