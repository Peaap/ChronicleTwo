# Exercise the publish gate offline. No token, packaging or GitHub writes.
#requires -Version 7.3
$ErrorActionPreference = 'Stop'
$gate = Join-Path $PSScriptRoot 'check-release-ci.ps1'

function git {
    switch ($args[0]) {
        status { if ($case -eq 'dirty') {' M game/src/main.cpp'} }
        'rev-parse' { 'abcdef' }
        default {throw "Unexpected git $args"}
    }
}
function gh {
    $command = "$args"
    $calls.Add($command)
    switch -Wildcard ($command) {
        'api repos/Peaap/ChronicleTwo/branches/windows-native *' {
            if ($case -eq 'behind') {'other'} else {'abcdef'}
        }
        'run list *' {
            if ($case -eq 'reuse') {'[{"databaseId":19,"status":"completed","conclusion":"success"}]'}
            else {'[]'}
        }
        'workflow run private-ci.yml --repo Peaap/ChronicleTwo --ref windows-native' {
            'https://github.com/Peaap/ChronicleTwo/actions/runs/19'
        }
        'run watch 19 *' {}
        'run view 19 *' {
            if ($case -eq 'failure') {'{"headSha":"abcdef","conclusion":"failure"}'}
            elseif ($case -eq 'mismatch') {'{"headSha":"other","conclusion":"success"}'}
            else {'{"headSha":"abcdef","conclusion":"success"}'}
        }
        default {throw "Unexpected gh $args"}
    }
}
foreach ($case in 'reuse','new','failure','mismatch','dirty','behind') {
    $calls = [Collections.Generic.List[string]]::new()
    $failed = $false
    try { & $gate } catch {
        if ($_.Exception.Message -notmatch '^(Private CI did not verify|Release checks require|Publish from the commit)') { throw }
        $failed = $true
    }
    if ($failed -ne ($case -notin 'reuse','new')) { throw "Incorrect gate decision for $case" }
    $dispatch = @($calls | Where-Object { $_ -like 'workflow run *' }).Count
    if ($dispatch -ne [int]($case -in 'new','failure','mismatch')) { throw "Unexpected dispatch for $case" }
    Write-Host "Passed $case"
}
