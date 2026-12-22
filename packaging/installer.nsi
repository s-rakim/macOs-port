; Mac Island & Dock: the installer for Windows 10 and 11.
; Installs for the current user (no administrator prompt) into
; %LOCALAPPDATA%\Programs\Mac Island & Dock, starts with Windows, and
; takes over from the original Muelle app and from Windhawk's copy of the
; island.
;
;   makensis /DVERSION=1.0.0 /DSTAGE=<folder with the built files> installer.nsi
;
; Silent: MacIslandDock-Setup.exe /S   (add /NOLAUNCH to not start it after)

Unicode true
ManifestDPIAware true
RequestExecutionLevel user
SetCompressor /SOLID lzma

!ifndef VERSION
  !define VERSION "1.0.0"
!endif
!ifndef STAGE
  !define STAGE "..\stage"
!endif
!ifndef OUTFILE
  !define OUTFILE "..\dist\MacIslandDock-Setup.exe"
!endif

!define PRODUCT "Mac Island & Dock"
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MacIslandDock"
!define MUELLE_UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Muelle"
!define WINDHAWK_MOD "SOFTWARE\Windhawk\Engine\Mods\mac-island-dock"

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "WinVer.nsh"
!include "x64.nsh"
; Muelle's verified taskbar restore (MIT): $MuelleTaskbarRestored, MUELLE_RESTORE_TASKBAR.
!include "..\dock-src\apps\settings\src-tauri\installer\taskbar.nsh"

Name "${PRODUCT}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\${PRODUCT}"
InstallDirRegKey HKCU "${UNINSTKEY}" "InstallLocation"
BrandingText "${PRODUCT} ${VERSION}"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${PRODUCT}"
VIAddVersionKey "FileDescription" "${PRODUCT} Setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "GPL-3.0 (island by caliberda); dock: Muelle, MIT"

!define MUI_ICON "${STAGE}\setup.ico"
!define MUI_UNICON "${STAGE}\setup.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\muelle.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start ${PRODUCT} now"
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\muelle-settings.exe"
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Open Settings"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${STAGE}\LICENSE.txt"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Var NoLaunch

; ---------------------------------------------------------------------------
; Helpers

; Sets $R9 to 1 while a process of that name runs (for any user it can see).
!macro IsRunning NAME
  nsExec::Exec 'cmd /c tasklist /NH /FI "IMAGENAME eq ${NAME}" | find /I "${NAME}"'
  Pop $R9
  ${If} $R9 == 0
    StrCpy $R9 1
  ${Else}
    StrCpy $R9 0
  ${EndIf}
!macroend

!macro QuitFrom DIR
  ${If} ${FileExists} "${DIR}\MacIsland.exe"
    nsExec::Exec '"${DIR}\MacIsland.exe" --quit'
    Pop $R9
  ${EndIf}
  ${If} ${FileExists} "${DIR}\muelle.exe"
    nsExec::Exec '"${DIR}\muelle.exe" --quit'
    Pop $R9
  ${EndIf}
!macroend

; Quits the dock (and its watchdog), the island and Settings, waits for them,
; then gives the Windows taskbar back (verified) with the dock stopped, as
; Muelle's own installer does. The dock hides it again when it starts.
!macro StopEverything
  !insertmacro QuitFrom "$INSTDIR"
  !insertmacro QuitFrom "$LOCALAPPDATA\Muelle"
  !insertmacro QuitFrom "$PROGRAMFILES64\Muelle"
  StrCpy $MuelleDockStopped 0
  StrCpy $R8 0
  ${Do}
    !insertmacro IsRunning "muelle.exe"
    ${If} $R9 = 0
      !insertmacro IsRunning "MacIsland.exe"
    ${EndIf}
    ${If} $R9 = 0
      StrCpy $MuelleDockStopped 1
      ${Break}
    ${EndIf}
    ${If} $R8 >= 25
      ; Still running after about 6 s: end them, then check they're gone.
      nsExec::Exec 'taskkill /F /IM muelle.exe'
      Pop $R9
      nsExec::Exec 'taskkill /F /IM MacIsland.exe'
      Pop $R9
      Sleep 500
      !insertmacro IsRunning "muelle.exe"
      ${If} $R9 = 0
        StrCpy $MuelleDockStopped 1
      ${EndIf}
      ${Break}
    ${EndIf}
    Sleep 250
    IntOp $R8 $R8 + 1
  ${Loop}
  nsExec::Exec 'taskkill /F /IM muelle-settings.exe'
  Pop $R9
  StrCpy $MuelleTaskbarRestored 0
  ${If} $MuelleDockStopped = 1
    !insertmacro MUELLE_RESTORE_TASKBAR
  ${EndIf}
  ; The genie's hook DLL can stay loaded in other programs for a moment:
  ; move it aside so the new copy can be written.
  Delete "$INSTDIR\muelle_hook.*.old"
  ${If} ${FileExists} "$INSTDIR\muelle_hook.dll"
    System::Call 'kernel32::GetTickCount() i.R7'
    Rename "$INSTDIR\muelle_hook.dll" "$INSTDIR\muelle_hook.$R7.old"
    Delete "$INSTDIR\muelle_hook.$R7.old"
  ${EndIf}
  ClearErrors
!macroend

Function StopRunning
  !insertmacro StopEverything
FunctionEnd

Function un.StopRunning
  !insertmacro StopEverything
FunctionEnd

; Runs the original Muelle's uninstaller silently and waits for it.
Function RemoveMuelle
  ReadRegStr $0 HKCU "${MUELLE_UNINSTKEY}" "UninstallString"
  ${If} $0 == ""
    ReadRegStr $0 HKLM "${MUELLE_UNINSTKEY}" "UninstallString"
  ${EndIf}
  ${If} $0 == ""
    Return
  ${EndIf}
  ; "C:\...\uninstall.exe" -> the path without quotes, and its folder.
  StrCpy $1 $0 1
  ${If} $1 == '"'
    StrCpy $0 $0 "" 1
    StrCpy $0 $0 -1
  ${EndIf}
  ${GetParent} $0 $1
  ${If} ${FileExists} $0
    DetailPrint "Removing the original Muelle app..."
    ExecWait '"$0" /S _?=$1' $2
    Delete $0
    RMDir $1
  ${EndIf}
FunctionEnd

; ---------------------------------------------------------------------------

Function .onInit
  ${IfNot} ${AtLeastWin10}
    MessageBox MB_ICONSTOP "${PRODUCT} needs Windows 10 or Windows 11."
    Abort
  ${EndIf}
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "${PRODUCT} needs 64-bit Windows."
    Abort
  ${EndIf}
  SetRegView 64
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/NOLAUNCH" $1
  ${IfNot} ${Errors}
    StrCpy $NoLaunch 1
  ${EndIf}
  ; The original Muelle installed: offer to remove it (recommended, on).
  ReadRegStr $0 HKCU "${MUELLE_UNINSTKEY}" "UninstallString"
  ReadRegStr $1 HKLM "${MUELLE_UNINSTKEY}" "UninstallString"
  ${If} $0 == ""
  ${AndIf} $1 == ""
    SectionSetFlags 1 0
    SectionSetText 1 ""
  ${EndIf}
FunctionEnd

Section "!${PRODUCT}" SecMain
  SectionIn RO
  SetRegView 64
  Call StopRunning

  SetOutPath "$INSTDIR"
  File "${STAGE}\muelle.exe"
  File "${STAGE}\muelle_hook.dll"
  File "${STAGE}\muelle-settings.exe"
  File "${STAGE}\MacIsland.exe"
  File "${STAGE}\LICENSE.txt"
  File "${STAGE}\LICENSE-Muelle.txt"
  File "${STAGE}\setup.ico"
  WriteUninstaller "$INSTDIR\uninstall.exe"

  CreateShortCut "$SMPROGRAMS\${PRODUCT}.lnk" "$INSTDIR\muelle.exe" "" "$INSTDIR\muelle.exe" 0
  CreateShortCut "$SMPROGRAMS\${PRODUCT} Settings.lnk" "$INSTDIR\muelle-settings.exe" "" "$INSTDIR\muelle-settings.exe" 0

  WriteRegStr HKCU "${UNINSTKEY}" "DisplayName" "${PRODUCT}"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTKEY}" "Publisher" "${PRODUCT}"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayIcon" "$INSTDIR\muelle.exe"
  WriteRegStr HKCU "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${UNINSTKEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKCU "${UNINSTKEY}" "EstimatedSize" "$0"
SectionEnd

Section "Remove the original Muelle app (recommended)" SecMuelle
  SetRegView 64
  Call RemoveMuelle
SectionEnd

Section "-Finish"
  SetRegView 64
  ; Start with Windows (after Muelle's uninstaller, which removes its own).
  nsExec::Exec '"$INSTDIR\muelle.exe" --autostart on'
  Pop $0

  ; Windhawk's copy of the island still on: both would fight over the top
  ; of the screen (and on Windows 11 the mod's dock would be a second dock).
  ClearErrors
  ReadRegDWORD $0 HKLM "${WINDHAWK_MOD}" "Disabled"
  ${IfNot} ${Errors}
  ${AndIf} $0 != 1
    ${IfNot} ${Silent}
      MessageBox MB_YESNO|MB_ICONINFORMATION "Windhawk's Mac Island & Dock mod is still on.$\r$\n$\r$\n${PRODUCT} includes the island now, so turn the mod off in Windhawk (or uninstall Windhawk). Until then the island here waits for it.$\r$\n$\r$\nOpen Windhawk now?" IDNO +2
      ExecShell "open" "$PROGRAMFILES64\Windhawk\windhawk.exe"
    ${EndIf}
  ${EndIf}

  ; WebView2 (the Settings window): part of Windows 11 and of current
  ; Windows 10; a link for the rare PC without it.
  ReadRegStr $0 HKLM "SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" "pv"
  ReadRegStr $1 HKCU "Software\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" "pv"
  ${If} $0 == ""
  ${AndIf} $1 == ""
  ${AndIfNot} ${Silent}
    MessageBox MB_YESNO|MB_ICONINFORMATION "The Settings window needs Microsoft Edge WebView2, which this PC doesn't have yet. The dock and island work without it.$\r$\n$\r$\nOpen the WebView2 download page?" IDNO +2
    ExecShell "open" "https://developer.microsoft.com/microsoft-edge/webview2/"
  ${EndIf}

  ${If} ${Silent}
  ${AndIf} $NoLaunch != 1
    Exec '"$INSTDIR\muelle.exe"'
  ${EndIf}
SectionEnd

LangString DESC_Main ${LANG_ENGLISH} "The dock, the island at the top of the screen (with Faisca) and their Settings."
LangString DESC_Muelle ${LANG_ENGLISH} "Uninstalls the original Muelle. Your dock settings, pinned apps and themes are kept and used here."
!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} $(DESC_Main)
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMuelle} $(DESC_Muelle)
!insertmacro MUI_FUNCTION_DESCRIPTION_END

; ---------------------------------------------------------------------------

Function un.onInit
  SetRegView 64
FunctionEnd

Section "Uninstall"
  SetRegView 64
  SetShellVarContext current
  Call un.StopRunning
  ${If} $MuelleTaskbarRestored <> 1
    SetErrorLevel 2
    MessageBox MB_ICONSTOP "The Windows taskbar couldn't be confirmed as restored, so nothing was removed. Try again in a moment (when Explorer is responding)." /SD IDOK
    Abort
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\muelle.exe"
    nsExec::Exec '"$INSTDIR\muelle.exe" --autostart off'
    Pop $0
    nsExec::Exec '"$INSTDIR\muelle.exe" --remove-claude-hooks'
    Pop $0
  ${EndIf}

  Delete "$INSTDIR\muelle.exe"
  Delete "$INSTDIR\muelle_hook.dll"
  Delete "$INSTDIR\muelle_hook.*.old"
  Delete "$INSTDIR\muelle-settings.exe"
  Delete "$INSTDIR\MacIsland.exe"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\LICENSE-Muelle.txt"
  Delete "$INSTDIR\setup.ico"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${PRODUCT}.lnk"
  Delete "$SMPROGRAMS\${PRODUCT} Settings.lnk"
  DeleteRegKey HKCU "${UNINSTKEY}"
  ; The dock's recovery folder (its taskbar record, logs, icon cache), only
  ; now that the taskbar is confirmed back; and where it notes autostart.
  RMDir /r "$LOCALAPPDATA\Muelle"
  DeleteRegKey HKCU "Software\Muelle"
  ; Kept for a later install: the settings (%APPDATA%\Muelle\config.json)
  ; and the island's saved values (HKCU\Software\MacIslandDock).
SectionEnd
