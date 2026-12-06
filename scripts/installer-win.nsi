; Swift Note S — Windows Per-User One-Click Setup Installer (NSIS)
; Built via: makensis /DAPP_VERSION=0.9.6 /DSTAGE_DIR=..\dist\SwiftNoteS-v0.9.6-win64 /DOUT_FILE=..\dist\SwiftNoteS-v0.9.6-win64-setup.exe scripts\installer-win.nsi

Unicode true

!ifndef APP_VERSION
  !define APP_VERSION "0.9.10"
!endif
!ifndef STAGE_DIR
  !define STAGE_DIR "..\dist\SwiftNoteS-v${APP_VERSION}-win64"
!endif
!ifndef OUT_FILE
  !define OUT_FILE "..\dist\SwiftNoteS-v${APP_VERSION}-win64-setup.exe"
!endif
!ifndef ICON_FILE
  !define ICON_FILE "..\native\assets\swiftnote_s.ico"
!endif

!include "MUI2.nsh"
!include "FileFunc.nsh"

Name "Swift note S ${APP_VERSION}"
OutFile "${OUT_FILE}"
InstallDir "$LOCALAPPDATA\Programs\SwiftNoteS"
InstallDirRegKey HKCU "Software\SwiftNoteS" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma

!define MUI_ICON "${ICON_FILE}"
!define MUI_UNICON "${ICON_FILE}"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\SwiftNoteS.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch Swift note S"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${STAGE_DIR}\LICENSE"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Vietnamese"

Section "Swift note S Core (Required)" SecCore
  SectionIn RO
  SetOutPath "$INSTDIR"

  ; Wait briefly if SwiftNoteS.exe is still exiting during an in-app silent update
  IfFileExists "$INSTDIR\SwiftNoteS.exe" 0 exe_unlocked
    StrCpy $R0 0
    retry_unlock:
      ClearErrors
      Delete "$INSTDIR\SwiftNoteS.exe"
      IfErrors 0 exe_unlocked
      IntOp $R0 $R0 + 1
      IntCmp $R0 25 exe_unlocked 0 exe_unlocked
      Sleep 200
      Goto retry_unlock
  exe_unlocked:

  File "${STAGE_DIR}\SwiftNoteS.exe"
  File "${STAGE_DIR}\LICENSE"
  File "${STAGE_DIR}\THIRD_PARTY_NOTICES.md"
  File "${STAGE_DIR}\register-swnote-assoc.ps1"

  SetOutPath "$INSTDIR\fonts"
  File /r "${STAGE_DIR}\fonts\*.*"

  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ; Start Menu Shortcuts
  CreateDirectory "$SMPROGRAMS\Swift note S"
  CreateShortcut "$SMPROGRAMS\Swift note S\Swift note S.lnk" "$INSTDIR\SwiftNoteS.exe" "" "$INSTDIR\SwiftNoteS.exe" 0
  CreateShortcut "$SMPROGRAMS\Swift note S\Uninstall Swift note S.lnk" "$INSTDIR\Uninstall.exe"

  ; Per-user Add/Remove Programs metadata
  WriteRegStr HKCU "Software\SwiftNoteS" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SwiftNoteS" "DisplayName" "Swift note S"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SwiftNoteS" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SwiftNoteS" "Publisher" "Swift note Contributors"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SwiftNoteS" "DisplayIcon" "$INSTDIR\SwiftNoteS.exe,0"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SwiftNoteS" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SwiftNoteS" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SwiftNoteS" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SwiftNoteS" "NoRepair" 1
SectionEnd

Section "Associate .swnote Documents" SecAssoc
  WriteRegStr HKCU "Software\Classes\.swnote" "" "SwiftNoteS.Document"
  WriteRegStr HKCU "Software\Classes\.swnote" "Content Type" "application/vnd.swiftnote.document"
  WriteRegStr HKCU "Software\Classes\SwiftNoteS.Document" "" "Swift Note S Document"
  WriteRegStr HKCU "Software\Classes\SwiftNoteS.Document\DefaultIcon" "" '"$INSTDIR\SwiftNoteS.exe",0'
  WriteRegStr HKCU "Software\Classes\SwiftNoteS.Document\shell\open\command" "" '"$INSTDIR\SwiftNoteS.exe" "%1"'
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

Section "Desktop Shortcut" SecDesktop
  CreateShortcut "$DESKTOP\Swift note S.lnk" "$INSTDIR\SwiftNoteS.exe" "" "$INSTDIR\SwiftNoteS.exe" 0
SectionEnd

Section "Uninstall"
  Delete "$DESKTOP\Swift note S.lnk"
  Delete "$SMPROGRAMS\Swift note S\Swift note S.lnk"
  Delete "$SMPROGRAMS\Swift note S\Uninstall Swift note S.lnk"
  RMDir "$SMPROGRAMS\Swift note S"

  Delete "$INSTDIR\SwiftNoteS.exe"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\THIRD_PARTY_NOTICES.md"
  Delete "$INSTDIR\register-swnote-assoc.ps1"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir /r "$INSTDIR\fonts"
  RMDir "$INSTDIR"

  DeleteRegKey HKCU "Software\Classes\.swnote"
  DeleteRegKey HKCU "Software\Classes\SwiftNoteS.Document"
  DeleteRegKey HKCU "Software\SwiftNoteS"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SwiftNoteS"
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

Function .onInstSuccess
  IfSilent 0 skip_relaunch
    ${GetParameters} $R0
    ${GetOptions} $R0 "/RELAUNCH" $R1
    IfErrors skip_relaunch
      Exec '"$INSTDIR\SwiftNoteS.exe"'
  skip_relaunch:
FunctionEnd
