# Puts CI screenshots and logs on the ci-results branch, in results\<Name>,
# so they can be looked at without downloading artifacts. Jobs run at once,
# so a rejected push starts again from the branch's new tip.
#   ./packaging/Publish-Results.ps1 windows-10-style shots
param(
    [Parameter(Mandatory)][string]$Name,
    [Parameter(Mandatory)][string]$From
)
$files = @(Get-ChildItem $From -File -ErrorAction SilentlyContinue)
$stage = Join-Path ($env:RUNNER_TEMP ?? [IO.Path]::GetTempPath()) "results-$Name"
Remove-Item -Recurse -Force $stage -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $stage | Out-Null
$files | Copy-Item -Destination $stage
"$env:GITHUB_SHA $env:ImageOS $(Get-Date -Format o)" | Set-Content (Join-Path $stage 'run.txt')

git config user.name 's-rakim'
git config user.email 's-rakim@users.noreply.github.com'
for ($try = 1; $try -le 5; $try++) {
    git fetch --depth 1 origin ci-results 2>$null
    if ($LASTEXITCODE -eq 0) {
        git checkout -q -f -B ci-results FETCH_HEAD
    } else {
        git checkout -q -f --orphan ci-results
        git rm -rfq --cached . 2>$null
    }
    $dest = "results/$Name"
    Remove-Item -Recurse -Force $dest -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force $dest | Out-Null
    Copy-Item "$stage\*" $dest
    git add -f $dest
    git commit -qm "Results for $Name at $env:GITHUB_SHA"
    git push -q origin ci-results
    if ($LASTEXITCODE -eq 0) { Write-Host "results shared ($($files.Count) files)"; exit 0 }
    Start-Sleep -Seconds (3 * $try)
}
Write-Host '::warning::could not share the results on ci-results'
exit 0
