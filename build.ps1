# Builds the standalone island (dist\MacIsland.exe) with the bundled
# LLVM-MinGW compiler. The island's big source is compiled only when it
# changed (it takes a few minutes).
#   .\build.ps1            build
#   .\build.ps1 -Clean     rebuild everything
param([switch]$Clean)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
# Windhawk's compiler copied into toolchain\ (its clang++.exe), or an LLVM-MinGW
# release there (x86_64-w64-mingw32-clang++.exe), as the CI build uses.
$cxx = Join-Path $root 'toolchain\bin\x86_64-w64-mingw32-clang++.exe'
if (-not (Test-Path $cxx)) { $cxx = Join-Path $root 'toolchain\bin\clang++.exe' }
$build = Join-Path $root 'build'
$dist = Join-Path $root 'dist'
New-Item -ItemType Directory -Force $build, $dist | Out-Null
if ($Clean) { Remove-Item "$build\*" -Force -ErrorAction SilentlyContinue }

$common = @(
    '-std=c++23', '-O2', '-target', 'x86_64-w64-mingw32',
    '-DUNICODE', '-D_UNICODE', '-DWINVER=0x0A00', '-D_WIN32_WINNT=0x0A00',
    '-D_WIN32_IE=0x0A00', '-DNTDDI_VERSION=0x0A000008', '-D__USE_MINGW_ANSI_STDIO=0',
    '-DWH_MOD', '-DWH_EDITING', '-DWIN32_LEAN_AND_MEAN', "-I$root\src\shim"
)
# C++/WinRT headers: Windhawk's compiler has them; for LLVM-MinGW they're
# generated into toolchain\winrt (cppwinrt -in local -out toolchain\winrt).
if (Test-Path "$root\toolchain\winrt\winrt") { $common += @('-isystem', "$root\toolchain\winrt") }

function Compile($src, $obj, $extra) {
    $srcPath = Join-Path $root $src
    $objPath = Join-Path $build $obj
    if ((Test-Path $objPath) -and (Get-Item $objPath).LastWriteTime -gt (Get-Item $srcPath).LastWriteTime -and
        (Get-Item $objPath).LastWriteTime -gt (Get-Item "$root\src\shim\windhawk_api.h").LastWriteTime -and
        ($src -notmatch 'runtime' -or (Get-Item $objPath).LastWriteTime -gt (Get-Item "$root\src\app\seed.inc").LastWriteTime)) {
        Write-Host "up to date: $obj"
        return
    }
    Write-Host "compiling $src ..."
    $sw = [Diagnostics.Stopwatch]::StartNew()
    & $cxx @common @extra -c $srcPath -o $objPath
    if ($LASTEXITCODE -ne 0) { throw "compile failed: $src" }
    Write-Host ("  done in {0:N0}s" -f $sw.Elapsed.TotalSeconds)
}

python "$root\tools\gen_defaults.py" "$root\src\island\mac-island-dock.wh.cpp" "$root\src\app\defaults.inc"
if (-not (Test-Path "$root\src\app\seed.inc")) { python "$root\tools\import_windhawk.py" "$root\src\app\seed.inc" }

# The mod's text points at Windhawk in a few places; the standalone app's copy
# points at its own Settings (tools\patch_island.py; the mod's file is unchanged).
python "$root\tools\patch_island.py" "$root\src\island\mac-island-dock.wh.cpp" "$build\island.cpp"
if ($LASTEXITCODE -ne 0) { throw 'patch_island.py failed' }
Compile 'build\island.cpp' 'island.o' @('-include', 'windhawk_api.h', '-Wno-everything')
Compile 'src\app\runtime.cpp' 'runtime.o' @('-Wall', '-Wno-unused-parameter', '-Wno-missing-field-initializers')

python "$root\tools\make_res.py" "$build\island.res" --manifest "$root\src\app\app.manifest" --version 3.5.0.0 `
    --string 'ProductName=Mac Island' --string 'FileDescription=Mac Island (standalone island of Mac Island & Dock)' `
    --string 'CompanyName=Mac Island & Dock' --string 'OriginalFilename=MacIsland.exe' `
    --string 'LegalCopyright=GPL-3.0; island by caliberda' | Out-Null

$libs = @('-lole32', '-loleaut32', '-lruntimeobject', '-lshell32', '-ldwmapi', '-lcomctl32', '-lgdi32',
    '-lmsimg32', '-ld2d1', '-ldwrite', '-lwlanapi', '-luuid', '-lversion', '-lbthprops', '-ldxva2',
    '-lshlwapi', '-lwinhttp', '-lwinmm', '-liphlpapi', '-lshcore', '-lcomdlg32', '-limm32', '-lsetupapi',
    '-lcfgmgr32', '-luserenv', '-lbcrypt', '-luser32', '-ladvapi32', '-lkernel32')
Write-Host 'linking dist\MacIsland.exe ...'
& $cxx -target x86_64-w64-mingw32 -static -mwindows -municode -O2 `
    "$build\island.o" "$build\runtime.o" "$build\island.res" @libs -o "$dist\MacIsland.exe"
if ($LASTEXITCODE -ne 0) { throw 'link failed' }
$size = (Get-Item "$dist\MacIsland.exe").Length / 1MB
Write-Host ("built dist\MacIsland.exe ({0:N1} MB)" -f $size)
