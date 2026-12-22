# Runs a command, showing its output and keeping it in
# $env:RUNNER_TEMP\logs\<Name>.log (shared on the ci-results branch when a
# build fails). Exits with the command's exit code.
#   ./packaging/Invoke-Logged.ps1 rust-tests 'cargo test --workspace'
param(
    [Parameter(Mandatory)][string]$Name,
    [Parameter(Mandatory)][string]$Command
)
$logs = Join-Path ($env:RUNNER_TEMP ?? [IO.Path]::GetTempPath()) 'logs'
New-Item -ItemType Directory -Force $logs | Out-Null
$log = Join-Path $logs "$Name.log"
$global:LASTEXITCODE = 0
$failed = $false
try {
    Invoke-Expression $Command 2>&1 | ForEach-Object { "$_" } | Tee-Object -FilePath $log
} catch {
    "$_" | Tee-Object -FilePath $log -Append
    $failed = $true
}
$code = $LASTEXITCODE
if ($failed -and -not $code) { $code = 1 }
exit $code
