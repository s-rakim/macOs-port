# Reports what of Muelle exists, as seen from outside the Claude app's package.
Add-Type -Namespace P -Name K -MemberDefinition '[DllImport("kernel32.dll", CharSet=CharSet.Unicode)] public static extern int GetCurrentPackageFullName(ref uint len, System.Text.StringBuilder name);'
$len = [uint32]0
$r = [P.K]::GetCurrentPackageFullName([ref]$len, $null)
"this shell: " + $(if ($r -eq 15700) { 'not packaged (real view)' } else { "packaged (code $r)" })
"uninstall entry: " + (Test-Path HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Muelle)
"program folder:  " + (Test-Path "$env:LOCALAPPDATA\Programs\Muelle")
"login task:      " + ((Get-ScheduledTask | Where-Object TaskName -like 'Muelle*' | ForEach-Object TaskName) -join ', ')
"processes:"
Get-Process muelle, muelle-settings -ErrorAction SilentlyContinue | ForEach-Object { "  $($_.ProcessName) $($_.Id) $($_.Path)" }
"done"
