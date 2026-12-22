# Installs Mac Island & Dock silently, starts it, checks that the dock and
# the island run (with their windows up), takes screenshots, opens Settings,
# then uninstalls it and checks the Windows taskbar is back. Used by CI.
#   ./packaging/Test-Install.ps1 -Setup dist\MacIslandDock-Setup.exe -Out shots
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Setup,
    [string]$Out = 'shots',
    [int]$Settle = 25
)
$ErrorActionPreference = 'Stop'
trap {
    if ($env:GITHUB_ACTIONS) { Write-Host "::error title=Install test stopped::$($_.Exception.Message) (line $($_.InvocationInfo.ScriptLineNumber))" }
    break
}
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
Start-Transcript -Path (Join-Path $Out 'checks.txt') -Force | Out-Null
$failures = [System.Collections.Generic.List[string]]::new()
function Test-Step([string]$what, [bool]$ok) {
    Write-Host ("{0}  {1}" -f ($(if ($ok) { 'ok  ' } else { 'FAIL' })), $what)
    if (-not $ok) {
        $failures.Add($what)
        # Shown on the run's summary page (and its check annotations).
        if ($env:GITHUB_ACTIONS) { Write-Host "::error title=Install check::$what" }
    }
}

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Win {
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowW(string cls, string title);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
'@
[Win]::SetProcessDPIAware() | Out-Null

function Save-Screen([string]$name) {
    $bounds = [System.Windows.Forms.SystemInformation]::VirtualScreen
    $bitmap = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.CopyFromScreen($bounds.Left, $bounds.Top, 0, 0, $bitmap.Size)
    $bitmap.Save((Join-Path $Out "$name.png"), [System.Drawing.Imaging.ImageFormat]::Png)
    $graphics.Dispose(); $bitmap.Dispose()
    Write-Host "screenshot: $name.png"
}

$os = Get-CimInstance Win32_OperatingSystem
Write-Host "Windows: $($os.Caption) $($os.Version)"
Save-Screen '0-before'

# ---- Install (silent, per user, no start).
$p = Start-Process $Setup -ArgumentList '/S', '/NOLAUNCH' -PassThru -Wait
Test-Step "installer exit code 0 (was $($p.ExitCode))" ($p.ExitCode -eq 0)
$dir = Join-Path $env:LOCALAPPDATA 'Programs\Mac Island & Dock'
foreach ($file in 'muelle.exe', 'muelle_hook.dll', 'muelle-settings.exe', 'MacIsland.exe', 'uninstall.exe') {
    Test-Step "installed $file" (Test-Path (Join-Path $dir $file))
}
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\MacIslandDock'
Test-Step 'listed in Apps & features' (Test-Path $key)
Test-Step 'Start menu shortcut' (Test-Path (Join-Path ([Environment]::GetFolderPath('Programs')) 'Mac Island & Dock.lnk'))

# The island's first-run assistant would cover the dock in the screenshots:
# mark it seen, as an island taken over from Windhawk already has.
$sid = [Security.Principal.WindowsIdentity]::GetCurrent().User.Value
$storage = 'HKCU:\Software\MacIslandDock\LocalStorage'
New-Item -Force $storage | Out-Null
New-ItemProperty -Force $storage -Name "setupDone_$sid" -Value '3.5.0' -PropertyType String | Out-Null
New-ItemProperty -Force $storage -Name "whatsNewTold_$sid" -Value '3.5.0' -PropertyType String | Out-Null
New-ItemProperty -Force $storage -Name 'islandPet' -Value 1 -PropertyType DWord | Out-Null
New-ItemProperty -Force $storage -Name 'islandPetCare' -Value 1 -PropertyType DWord | Out-Null

# ---- Start the dock: it starts the island.
Start-Process (Join-Path $dir 'muelle.exe') -WorkingDirectory $dir
Start-Sleep -Seconds $Settle
$dock = Get-Process muelle -ErrorAction SilentlyContinue
$island = Get-Process MacIsland -ErrorAction SilentlyContinue
Test-Step 'the dock runs' ($null -ne $dock)
Test-Step 'the island runs' ($null -ne $island)
Test-Step "the island's host window" ([Win]::FindWindowW('MacIslandDock.IslandHost', [NullString]::Value) -ne [IntPtr]::Zero)
Test-Step "the island's window" ([Win]::FindWindowW('WindhawkMacIslandDockIsland', [NullString]::Value) -ne [IntPtr]::Zero)
Save-Screen '1-dock-and-island'

# ---- Settings.
Start-Process (Join-Path $dir 'muelle-settings.exe') -WorkingDirectory $dir
Start-Sleep -Seconds 10
Test-Step 'Settings opens' ($null -ne (Get-Process muelle-settings -ErrorAction SilentlyContinue))
Save-Screen '2-settings'
Get-Process muelle-settings -ErrorAction SilentlyContinue | Stop-Process -Force

# ---- Still running after all that (no crash).
Start-Sleep -Seconds 5
Test-Step 'the dock still runs' ($null -ne (Get-Process muelle -ErrorAction SilentlyContinue))
Test-Step 'the island still runs' ($null -ne (Get-Process MacIsland -ErrorAction SilentlyContinue))

# Logs, for a look either way.
foreach ($log in "$env:LOCALAPPDATA\Muelle\muelle.log", "$env:LOCALAPPDATA\MacIslandDock\island.log") {
    if (Test-Path $log) { Copy-Item $log $Out }
}

# ---- Uninstall (silent); it waits with _?= and leaves only itself.
$p = Start-Process (Join-Path $dir 'uninstall.exe') -ArgumentList '/S', "_?=$dir" -PassThru -Wait
Test-Step "uninstaller exit code 0 (was $($p.ExitCode))" ($p.ExitCode -eq 0)
Start-Sleep -Seconds 3
Test-Step 'the dock stopped' ($null -eq (Get-Process muelle -ErrorAction SilentlyContinue))
Test-Step 'the island stopped' ($null -eq (Get-Process MacIsland -ErrorAction SilentlyContinue))
Test-Step 'program files removed' (-not (Test-Path (Join-Path $dir 'muelle.exe')))
Test-Step 'removed from Apps & features' (-not (Test-Path $key))
$tray = [Win]::FindWindowW('Shell_TrayWnd', [NullString]::Value)
Test-Step 'the Windows taskbar is back' ($tray -ne [IntPtr]::Zero -and [Win]::IsWindowVisible($tray))
Save-Screen '3-after-uninstall'

Stop-Transcript | Out-Null
if ($failures.Count) {
    throw "$($failures.Count) check(s) failed: $($failures -join '; ')"
}
Write-Host 'all checks passed'
