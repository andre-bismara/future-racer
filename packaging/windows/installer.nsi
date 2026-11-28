; Future Racer - EXE installer (NSIS). Built by tools/build.sh
Unicode true
!include "MUI2.nsh"
Name "Future Racer"
OutFile "${OUT}/FutureRacer-1.0.0-Setup.exe"
InstallDir "$PROGRAMFILES64\Future Racer"
RequestExecutionLevel admin
!define MUI_ICON "${ROOT}/assets/icon.ico"
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\FutureRacer"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\FutureRacer.exe"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
Section
  SetRegView 64
  SetShellVarContext all
  SetOutPath "$INSTDIR"
  File "${STAGE}/FutureRacer.exe"
  File "${STAGE}/README.txt"
  File "${STAGE}/THIRD-PARTY.txt"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\Future Racer.lnk" "$INSTDIR\FutureRacer.exe"
  CreateShortcut "$DESKTOP\Future Racer.lnk" "$INSTDIR\FutureRacer.exe"
  WriteRegStr HKLM "${UNKEY}" "DisplayName" "Future Racer"
  WriteRegStr HKLM "${UNKEY}" "DisplayVersion" "1.0.0"
  WriteRegStr HKLM "${UNKEY}" "DisplayIcon" "$INSTDIR\FutureRacer.exe"
  WriteRegStr HKLM "${UNKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd
Section "Uninstall"
  SetRegView 64
  SetShellVarContext all
  Delete "$INSTDIR\FutureRacer.exe"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\THIRD-PARTY.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Future Racer.lnk"
  Delete "$DESKTOP\Future Racer.lnk"
  DeleteRegKey HKLM "${UNKEY}"
SectionEnd
