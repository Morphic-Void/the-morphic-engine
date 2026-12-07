# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

function Test-ModuleInventory([string] $Engine, [string] $Runtime, [int] $Workers) {
    $configRoot = Join-Path $Runtime 'separate config'
    $null = New-Item -ItemType Directory -Path $configRoot -Force
    $entry = '{"id":"executive.lifecycle","role":"executive","file":"package:/bin/MorphicLifecycleExecutive.${module_extension}"}'
    $extra = '{"id":"unused","role":"rendering","file":"package:/bin/absent.${module_extension}"}'
    $valid = '{"schemaVersion":1,"modules":[' + $entry + '],"defaults":{"executive":"executive.lifecycle"}}'
    $two = $valid.Replace($entry, "$entry,$extra")
    $cases = [ordered]@{}
    $alternative = $entry.Replace('executive.lifecycle', 'executive.alternative').Replace('MorphicLifecycleExecutive.', 'MorphicLifecycleExecutiveAlternative.')
    $cases['alternate-default'] = @($valid.Replace($entry, "$entry,$alternative").Replace('"executive":"executive.lifecycle"', '"executive":"executive.alternative"'), 0, 'ready')
    $cases['absolute-locator'] = @($valid, 0, 'ready')
    $cases['unused-missing'] = @($two, 0, 'ready')
    $cases['selected-missing'] = @($valid.Replace('MorphicLifecycleExecutive.', 'Absent.'), 1, 'unresolved')
    $cases['invalid-native-image'] = @($valid.Replace('package:/bin/MorphicLifecycleExecutive.${module_extension}', 'dev-source:/test_input.tga'), 1, 'binding')
    $cases['wrong-name'] = @($valid.Replace('executive.lifecycle', 'wrong.name'), 1, 'descriptor')
    $cases['wrong-role'] = @($valid.Replace('MorphicLifecycleExecutive.', 'MorphicAudio.'), 1, 'descriptor')
    $cases['missing-query'] = @($valid.Replace('MorphicLifecycleExecutive.', 'MorphicLifecycleMissingIdentity.'), 1, 'descriptor')
    foreach ($fault in @('descriptor-size', 'descriptor-version', 'descriptor-tail')) {
        $cases[$fault] = @($valid, 1, 'descriptor')
    }
    foreach ($fault in @('execution-layout', 'execution-old-size', 'execution-contract-omitted', 'execution-contract-wrong', 'invocation-layout', 'intent-layout', 'progress-layout')) {
        $cases[$fault] = @($valid, 1, 'abi')
    }
    $name = 'A' + ('_-.' * 42)
    $path = 'package:/' + ('x' * 1014)
    $bounded = $two.Replace('"unused"', ('"' + $name + '"')).Replace('package:/bin/absent.${module_extension}', $path)
    $cases['max-name-and-file'] = @($bounded, 0, 'ready')
    $cases['long-name'] = @($bounded.Replace($name, ($name + 'a')), 1, 'parse')
    $cases['long-file'] = @($bounded.Replace($path, ($path + 'a')), 1, 'parse')
    $cases['byte-limit'] = @($valid.PadRight(256kb), 0, 'ready')
    $cases['byte-overflow'] = @($valid.PadRight(256kb + 1), 1, 'parse')
    $rows = @(1..256 | ForEach-Object { $extra.Replace('unused', "unused$_") })
    $cases['entry-limit'] = @($valid.Replace($entry, ($entry + ',' + ($rows[0..254] -join ','))), 0, 'ready')
    $cases['entry-overflow'] = @($valid.Replace($entry, ($entry + ',' + ($rows -join ','))), 1, 'parse')
    $cases['strict-json'] = @($valid.Replace('1,', '0x1,'), 1, 'parse')
    $cases['extra-root'] = @($valid.Replace('"modules"', '"other":0,"modules"'), 1, 'parse')
    $cases['trailing-comma'] = @($valid.Replace('"}}', '"},}'), 1, 'parse')
    $cases['duplicate-root'] = @($valid.Replace('"modules"', '"modules":[],"modules"'), 1, 'parse')
    $cases['duplicate-entry-field'] = @($valid.Replace('"id":', '"id":"unused","id":'), 1, 'parse')
    $cases['duplicate-default'] = @($valid.Replace('"executive":', '"executive":"other","executive":'), 1, 'parse')
    $cases['duplicate-id'] = @($valid.Replace($entry, "$entry,$entry"), 1, 'parse')
    $cases['unknown-entry-field'] = @($valid.Replace('"file"', '"path"'), 1, 'parse')
    $cases['wrong-type'] = @($valid.Replace('[' + $entry + ']', $entry), 1, 'parse')
    $cases['wrong-version'] = @($valid.Replace('Version":1', 'Version":2'), 1, 'parse')
    $cases['invalid-id'] = @($two.Replace('"unused"', '"-unused"'), 1, 'parse')
    $cases['invalid-role'] = @($two.Replace('"rendering"', '"render"'), 1, 'parse')
    $cases['unknown-root'] = @($two.Replace('package:/bin/absent', 'unknown:/absent'), 1, 'parse')
    $cases['traversal'] = @($two.Replace('bin/absent', '../absent'), 1, 'parse')
    $cases['unknown-macro'] = @($two.Replace('${module_extension}', '${unknown}'), 1, 'parse')
    $cases['missing-default'] = @($valid.Replace('"executive":"executive.lifecycle"', ''), 1, 'parse')
    $cases['wrong-default'] = @($two.Replace('"executive":"executive.lifecycle"', '"executive":"unused"'), 1, 'parse')
    $cases['dangling-default'] = @($two.Replace('"executive":"executive.lifecycle"', '"executive":"absent"'), 1, 'parse')
    $cases['excess-depth'] = @($valid.Replace($entry, ('[' * 2000 + $entry + ']' * 2000)), 1, 'parse')

    foreach ($name in $cases.Keys) {
        $text, $expected, $stage = $cases[$name]
        $inventory = Join-Path $configRoot "$name.json"
        $config = Join-Path $configRoot "$name.cfg"
        [IO.File]::WriteAllText($inventory, $text, [Text.UTF8Encoding]::new($false))
        $tag = "inventory-$name"
        $locator = if ($name -eq 'absolute-locator') { $inventory } else { "$name.json" }
        [IO.File]::WriteAllLines($config, @("module-inventory=$locator", "host-workers=$Workers",
            "log-tag=$tag", 'log-directory=development/logical-roots/test-logs'), [Text.UTF8Encoding]::new($false))
        $process = [Diagnostics.Process]::new()
        try {
            $process.StartInfo.FileName = $Engine
            $process.StartInfo.WorkingDirectory = $Runtime
            $process.StartInfo.UseShellExecute = $false
            $process.StartInfo.CreateNoWindow = $true
            $process.StartInfo.Environment['MORPHIC_INVENTORY_FIXTURE'] = $name
            $process.StartInfo.Environment['MORPHIC_LIFECYCLE_CASE'] = 'shutdown'
            $process.StartInfo.ArgumentList.Add($config)
            if (!$process.Start() -or !$process.WaitForExit(30000)) { throw "$name watchdog expired. Inspect $Runtime." }
            if ($process.ExitCode -ne $expected) { throw "$name exit $($process.ExitCode), expected $expected. Inspect $Runtime." }
            $log = Join-Path $Runtime "development/logical-roots/test-logs/morphic_debug.$tag.p$($process.Id).log"
            $events = Get-Content -Raw -LiteralPath $log
            $adopted = $events.Contains('Module inventory adopted before Executive selection')
            $ready = $events.Contains('Executive started after asynchronous binding')
            $stages = @('Worker starting', 'Filesystem image ready before Executive bootstrap')
            if ($stage -ne 'parse') { $stages += 'Module inventory adopted before Executive selection' }
            if ($stage -eq 'ready') { $stages += @('Module loaded and bound on Host worker', 'Executive started after asynchronous binding') }
            $previousOrdinal = 0L
            foreach ($milestone in $stages) {
                $match = [regex]::Match($events, '\[(\d+)\][^\r\n]*' + [regex]::Escape($milestone))
                if (!$match.Success -or ([long]$match.Groups[1].Value -le $previousOrdinal)) {
                    throw "$name startup order failed at $milestone. Inspect $log."
                }
                $previousOrdinal = [long]$match.Groups[1].Value
            }
            if (($adopted -ne ($stage -ne 'parse')) -or ($ready -ne ($stage -eq 'ready'))) {
                throw "$name startup boundary failed. Inspect $log."
            }
            if (($stage -eq 'parse') -and !$events.Contains('Module inventory rejected')) { throw "$name missing rejection. Inspect $log." }
            if (($stage -eq 'abi') -and !$events.Contains('binding or installation failed: implementation executive.lifecycle')) {
                throw "$name missing ABI rejection. Inspect $log."
            }
            if (($stage -eq 'unresolved') -and !$events.Contains('Executive module lifecycle failed, status 5')) {
                throw "$name missing binding failure for unresolved file. Inspect $log."
            }
            if (($stage -eq 'binding') -and ($events -notmatch 'Module native load failed: implementation executive.lifecycle, native code [1-9][0-9]*')) {
                throw "$name missing Windows loader error code. Inspect $log."
            }
            if (($stage -eq 'descriptor') -and !$events.Contains('Module descriptor rejected')) { throw "$name missing descriptor rejection. Inspect $log." }
            if (($stage -eq 'ready') -and ([regex]::Matches($events, 'Module loaded and bound on Host worker').Count -ne 1)) {
                throw "$name activated an unexpected module. Inspect $log."
            }
            Write-Output "host1a1-inventory/$name exit $($process.ExitCode) $log"
        }
        finally { $process.Dispose() }
    }
}
