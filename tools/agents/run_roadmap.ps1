# Runs docs/port/unified-native-roadmap.md unattended.
# Each phase: Codex builds, Claude reviews (read-only), Codex fixes, Claude re-reviews.
# After R8 is approved, Codex runs the R9 release gate. Rerun the same command to resume.
param(
    [ValidateSet('R1','R2','R3','R4','R5','R6','R7','R8','R9')][string]$Through = 'R9',
    [ValidateRange(1, 10)][int]$MaxReviews = 3,
    [string]$Branch = 'unified-native',
    [switch]$Check
)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = New-Object System.Text.UTF8Encoding $false
$OutputEncoding = New-Object System.Text.UTF8Encoding $false

$repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$workRoot = Split-Path -Parent $repo
$logs = Join-Path $workRoot 'outputs/roadmap-run'
$buildDir = Join-Path $workRoot 'windows-native-build'
$stateFile = Join-Path $logs 'state.json'
$roadmap = 'docs/port/unified-native-roadmap.md'
$progress = 'docs/port/unified-native-progress.md'
$phases = @('R1','R2','R3','R4','R5','R6','R7','R8','R9')
Set-Location -LiteralPath $repo

function Stop-Run([string]$Message) {
    Write-Host "`nSTOPPED: $Message" -ForegroundColor Yellow
    Write-Host "Logs: $logs"
    exit 1
}
function Invoke-Git {
    $result = & git @args
    if ($LASTEXITCODE) { Stop-Run "git $($args -join ' ') failed." }
    return $result
}
function Save-State { $state | ConvertTo-Json | Set-Content -LiteralPath $stateFile -Encoding ASCII }
function Get-Verdict([string]$File, [string]$Name, [string[]]$Allowed) {
    # Only the last non-empty line counts, so quoted instructions cannot be mistaken for a verdict.
    if (!(Test-Path -LiteralPath $File)) { return '' }
    $last = Get-Content -LiteralPath $File -Encoding UTF8 | Where-Object { $_.Trim() } | Select-Object -Last 1
    if ("$last" -match "^[\s*``]*${Name}:\s*([A-Z]+)[\s*``.]*$" -and $Allowed -ccontains $Matches[1]) { return $Matches[1] }
    return ''
}
function Invoke-Codex([string]$Prompt, [string]$Label) {
    $out = Join-Path $logs "$Label.md"
    if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out }
    Write-Host "`n=== Codex: $Label  $(Get-Date -Format 'HH:mm') ===" -ForegroundColor Cyan
    $options = @('exec', '--approve-for-me', '-C', $repo, '--add-dir', $buildDir, '--add-dir', $logs, '-o', $out, '-')
    $Prompt | & codex @options | Out-Host
    if ($LASTEXITCODE) { Stop-Run "Codex exited with code $LASTEXITCODE during $Label. If this is a usage limit, rerun the same command later." }
    return $out
}
function Invoke-Claude([string]$Prompt, [string]$Label) {
    $out = Join-Path $logs "$Label.md"
    Write-Host "`n=== Claude: $Label  $(Get-Date -Format 'HH:mm') ===" -ForegroundColor Magenta
    $tools = 'Read,Grep,Glob,Bash(git log *),Bash(git show *),Bash(git diff *)'
    $options = @('-p', '--permission-mode', 'dontAsk', '--allowedTools', $tools, '--disallowedTools', 'Edit,Write,NotebookEdit')
    $text = $Prompt | & claude @options
    $code = $LASTEXITCODE
    $text | Set-Content -LiteralPath $out -Encoding UTF8
    $text | Out-Host
    if ($code) { Stop-Run "Claude exited with code $code during $Label. If this is a usage limit, rerun the same command later." }
    return $out
}

# Checks
foreach ($tool in @('git', 'codex', 'claude')) {
    if (!(Get-Command $tool -ErrorAction SilentlyContinue)) { Stop-Run "'$tool' was not found. Install its command-line version and sign in first." }
}
& git ls-files --error-unmatch $roadmap | Out-Null
if ($LASTEXITCODE) { Stop-Run "Commit $roadmap first." }
New-Item -ItemType Directory -Force -Path $logs, $buildDir | Out-Null
$state = [pscustomobject]@{ branch = $Branch; done = @(); current = ''; base = ''; stage = ''; review = '' }
if (Test-Path -LiteralPath $stateFile) {
    $state = Get-Content -LiteralPath $stateFile -Raw | ConvertFrom-Json
    $state.done = @($state.done)
}
if (!$state.current) {
    $dirty = @(Invoke-Git status --porcelain --untracked-files=no)
    if ($dirty.Count) { Stop-Run "Commit or stash these changes first, so the agents can't mix them into their work:`n$($dirty -join "`n")" }
}
if ($Check) {
    Write-Host "Ready. Tools found, roadmap committed. Finished phases: $(if ($state.done.Count) { $state.done -join ', ' } else { 'none' })."
    exit 0
}

# Branch
$onBranch = Invoke-Git branch --show-current
if ($onBranch -ne $state.branch) {
    if ($state.current -or $state.done.Count) { Stop-Run "This run belongs on branch '$($state.branch)', but '$onBranch' is checked out." }
    & git show-ref --verify --quiet "refs/heads/$($state.branch)"
    if ($LASTEXITCODE -eq 0) { Stop-Run "Branch '$($state.branch)' already exists. Pass another name with -Branch." }
    Invoke-Git switch -c $state.branch | Out-Host
}

$rules = @"
Rules:
- Read AGENTS.md and $roadmap first. Work only on the phase named above.
- Build with tools/pc-build/build_windows_native.ps1 -Tests. It uses WSL2, which works on this machine.
- Use disposable profiles. Never touch real saves or ../windows-native-profile.
- Commit locally in small steps, including tools/kazarov if you change it. Never push, publish, switch branches or rewrite history.
- Never weaken or delete a test to make it pass. Never claim a check passed unless you ran it.
- Keep the native starter and the migration path from earlier WPF packages working.
- If a choice is unclear, pick the simplest reversible option and log it in $progress.
- Mark checks that need a person (physical controller, hotplug, judging visuals) NEEDS MANUAL CHECK in $progress. They do not block the phase.
"@

foreach ($phase in $phases) {
    if ($state.done -contains $phase) { if ($phase -eq $Through) { break } else { continue } }
    if ($state.current -ne $phase) {
        $state.current = $phase; $state.base = "$(Invoke-Git rev-parse HEAD)"; $state.stage = 'build'; Save-State
    }
    if ($phase -eq 'R9') {
        $task = @"
Run the R9 release gate in $roadmap. Phases R1-R8 are built and reviewed.
Run every native suite and replay, the 25-load soak test and the recovery tests. Fix failures, commit the fixes and rerun what they affect.
Keep WPF retired. Test upgrades with an isolated copy of a legacy release.
Record results in $progress and commit it. Your final message must list what passed, what failed and what needs a manual check.
"@
    } else {
        $task = @"
Complete phase $phase of $roadmap.
Create $progress if it is missing. Split $phase into small items there, using the roadmap's Acceptance column as the "done when". If the phase is partly finished, continue from the first unfinished item.
For each item: implement, build, run its focused tests, commit, record the evidence and continue without asking.
Leave the full suites and the soak test for R9. The phase's own acceptance test must run and pass now.
After 3 failed approaches on something the phase needs, report BLOCKED.
"@
    }

    if ($state.stage -eq 'build') {
        $report = Invoke-Codex "$task`n`n$rules`n`nEnd your final message with exactly one of these as the last line:`nPHASE: DONE`nPHASE: BLOCKED" "$phase-build"
        $result = Get-Verdict $report 'PHASE' @('DONE', 'BLOCKED')
        if ($result -ne 'DONE') { Stop-Run "$phase is $(if ($result) { $result } else { 'missing a result' }). Read $report" }
        if ("$(Invoke-Git rev-parse HEAD)" -eq $state.base) { Stop-Run "$phase was reported done without any commits. Read $report" }
        $state.stage = 'review'; Save-State
    }

    if ($phase -ne 'R9') {
        $approved = $false
        for ($round = 1; $round -le $MaxReviews; $round++) {
            if ($state.stage -ne 'fix') {
            $left = @(Invoke-Git status --porcelain --untracked-files=no)
            if ($left.Count) { Stop-Run "$phase left uncommitted changes, which the review would miss:`n$($left -join "`n")" }
            $head = "$(Invoke-Git rev-parse HEAD)"
            $review = Invoke-Claude @"
Review phase $phase of $roadmap. Do not change anything.
Read the phase's Acceptance text, $progress, and the commits in $($state.base)..$head (git log, git diff, git show). If the tools/kazarov pointer changed, review those commits too.
Look for bugs, unmet acceptance criteria, missed cleanup, stale state between sessions, risk to saves, weakened tests, and claims in $progress without evidence. Suggest a concrete change for each finding, with file and line, most serious first.
Items marked NEEDS MANUAL CHECK are fine if a person really is needed.
Ask for changes only for problems worth fixing before the next phase. List minor ideas separately as optional.
End with exactly one of these as the last line:
VERDICT: PASS
VERDICT: CHANGES
"@ "$phase-review-$round"
            $verdict = Get-Verdict $review 'VERDICT' @('PASS', 'CHANGES')
            if (!$verdict) { Stop-Run "Claude's review had no verdict. Read $review" }
            if ($verdict -eq 'PASS') { $approved = $true; break }
            $state.stage = 'fix'; $state.review = $review; Save-State
            if ($round -eq $MaxReviews) { break }
            }
            $fix = Invoke-Codex @"
Claude reviewed phase $phase of $roadmap. Read the review at $($state.review)
Fix each valid finding. If one is wrong, explain why in $progress. Optional ideas are up to you.
Rebuild, rerun the affected tests and the phase's acceptance test, then commit.

$rules

End your final message with exactly one of these as the last line:
PHASE: DONE
PHASE: BLOCKED
"@ "$phase-fix-$round"
            if ((Get-Verdict $fix 'PHASE' @('DONE', 'BLOCKED')) -ne 'DONE') { Stop-Run "$phase fixes were not completed. Read $fix" }
            $state.stage = 'review'; Save-State
        }
        if (!$approved) { Stop-Run "$phase still needs changes after $MaxReviews reviews. Read $($state.review). Rerun the same command to let Codex keep trying." }
    }
    $state.done = @($state.done) + $phase; $state.current = ''; $state.base = ''; $state.stage = ''; $state.review = ''; Save-State
    Write-Host "`n$phase finished." -ForegroundColor Green
    if ($phase -eq $Through) { break }
}
Write-Host "`nDone through $Through on branch '$($state.branch)'. Check $progress for NEEDS MANUAL CHECK items. Logs: $logs" -ForegroundColor Green
