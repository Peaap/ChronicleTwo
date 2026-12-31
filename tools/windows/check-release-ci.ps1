#requires -Version 7.3
# Run from the source checkout before publishing to the separate public repository.
$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true
$source = 'Peaap/ChronicleTwo'
$branch = 'windows-native'
$workflow = 'private-ci.yml'

function Get-ReleaseCommit {
    if (git status --porcelain --ignore-submodules=none) {
        throw 'Release checks require a clean source checkout and pinned Kazarov commit.'
    }
    $commit = git rev-parse HEAD
    $remote = gh api "repos/$source/branches/$branch" --jq '.commit.sha'
    if (!$commit -or $remote -ne $commit) {
        throw "Publish from the commit at $source/$branch."
    }
    return $commit
}

$sha = Get-ReleaseCommit
$latest = gh run list --repo $source --workflow $workflow --branch $branch --commit $sha --limit 1 --json databaseId,status,conclusion | ConvertFrom-Json
if ($latest -and ($latest.status -ne 'completed' -or $latest.conclusion -eq 'success')) {
    $id = $latest.databaseId
} else {
    $url = gh workflow run $workflow --repo $source --ref $branch
    if ("$url" -notmatch '/actions/runs/(\d+)') {
        throw "Could not identify the dispatched workflow. Check GitHub Actions and retry once Private CI passes on $sha."
    }
    $id = $Matches[1]
}
Write-Host "Checking https://github.com/$source/actions/runs/$id"
if (!$latest -or $latest.databaseId -ne $id -or $latest.status -ne 'completed') {
    gh run watch $id --repo $source --exit-status --interval 30 --compact
}
$check = gh run view $id --repo $source --json conclusion,headSha | ConvertFrom-Json
if ($check.conclusion -ne 'success' -or $check.headSha -ne $sha -or (Get-ReleaseCommit) -ne $sha) {
    throw "Private CI did not verify the current release commit $sha."
}
Write-Host "Windows CI passed for $sha."
