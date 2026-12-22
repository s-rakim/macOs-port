# Builds the dock (the Muelle fork in dock-src) with Rust's gnullvm target and
# the bundled LLVM-MinGW linker. Output: dock-src\target\x86_64-pc-windows-gnullvm\release
#   .\build-dock.ps1               dock + minimize hook
#   .\build-dock.ps1 -Settings     the settings app too
param([switch]$Settings, [switch]$Debug)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$env:PATH = "$root\toolchain\bin;$env:USERPROFILE\.cargo\bin;$env:PATH"
$env:CARGO_TERM_COLOR = 'never'

# The dock's resources (manifest, icon, version), written without rc/windres.
$resDir = "$root\dock-src\target\mid-res"
New-Item -ItemType Directory -Force $resDir | Out-Null
$version = (Select-String -Path "$root\dock-src\Cargo.toml" -Pattern '^version\s*=\s*"([^"]+)"').Matches[0].Groups[1].Value
python "$root\tools\make_res.py" "$resDir\muelle.res" --manifest "$root\dock-src\apps\dock\muelle.manifest" `
    --icon "$root\dock-src\assets\brand\muelle.ico" --version "$version.0" `
    --string 'ProductName=Mac Island & Dock' --string 'FileDescription=Mac Island & Dock - dock (Muelle fork)' `
    --string 'CompanyName=Mac Island & Dock' --string 'OriginalFilename=muelle.exe' `
    --string 'LegalCopyright=Muelle (c) 2026 Muelle contributors, MIT' | Out-Null
$env:MID_DOCK_RES = "$resDir\muelle.res"

Push-Location "$root\dock-src"
try {
    $packages = @('-p', 'muelle', '-p', 'muelle-hook')
    if ($Settings) { $packages += @('-p', 'muelle-settings') }
    $buildProfile = if ($Debug) { @() } else { @('--release') }
    $sw = [Diagnostics.Stopwatch]::StartNew()
    & cargo build @buildProfile @packages 2>&1 | ForEach-Object { "$_" } |
        Where-Object { $_ -notmatch '^\s*(Compiling|Downloaded|Downloading|Updating|Locking|Adding|Blocking|cargo:)' }
    if ($LASTEXITCODE -ne 0) { throw "cargo build failed ($LASTEXITCODE)" }
    Write-Host ("dock built in {0:N0}s" -f $sw.Elapsed.TotalSeconds)
    # Rust's gnullvm programs need LLVM's unwinder next to them.
    $outDir = "$root\dock-src\target\x86_64-pc-windows-gnullvm\$(if ($Debug) { 'debug' } else { 'release' })"
    foreach ($dll in "$root\toolchain\x86_64-w64-mingw32\bin\libunwind.dll", "$root\toolchain\bin\libunwind.dll") {
        if ((Test-Path $dll) -and (Test-Path $outDir)) { Copy-Item $dll $outDir -Force; break }
    }
} finally {
    Pop-Location
}
