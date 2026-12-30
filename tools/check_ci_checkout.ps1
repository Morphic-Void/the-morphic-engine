# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

# Each Windows CI build step starts a fresh shell. Only its children may
# reuse the job's policy result after verifying the checkout.
param([string] $PolicyResult)

$ErrorActionPreference = 'Stop'
if (!$env:GITHUB_SHA -or !$env:MORPHIC_POLICY_JOB) { throw 'Missing Windows CI job identity.' }
if ($PSBoundParameters.ContainsKey('PolicyResult') -and $PolicyResult -ne 'success') {
    throw 'Windows CI policy validation did not succeed.'
}

$tracked = git diff --name-only --ignore-submodules=none $env:GITHUB_SHA --
if ($LASTEXITCODE) { throw 'Cannot check tracked files against the CI revision.' }
# Include ignored additions. Build and runtime outputs are outside policy scope.
$added = git ls-files --others -- ':!build' ':!development/logical-roots'
if ($LASTEXITCODE) { throw 'Cannot check for new files in the checkout.' }
$external = git submodule foreach --quiet 'git ls-files --others'
if ($LASTEXITCODE) { throw 'Cannot check for new files in submodules.' }
if ($tracked -or $added -or $external) {
    throw "Windows CI checkout changed. Start a fresh validation job.`n$tracked`n$added`n$external"
}

if ($PolicyResult -eq 'success') {
    $env:MORPHIC_POLICY_VALIDATED = $env:MORPHIC_POLICY_JOB
}
