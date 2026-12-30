; NSIS installer script for simple-image-filter (Windows x64)
; Build with:
;   makensis -DVERSION=2.0.0 -DAPP_DIR=dist\simple-image-filter ^
;            -DOUT_FILE=dist\simple-image-filter-2.0.0-windows-x64-setup.exe ^
;            packaging\windows\installer.nsi

Unicode True

!ifndef VERSION
  !define VERSION "2.0.0"
!endif
!ifndef APP_DIR
  !define APP_DIR "dist\simple-image-filter"
!endif
!ifndef OUT_FILE
  !define OUT_FILE "dist\simple-image-filter-${VERSION}-windows-x64-setup.exe"
!endif

!define APP_NAME "Simple Image Filter"
!define APP_EXE "simple-image-filter.exe"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\SimpleImageFilter"

Name "${APP_NAME} ${VERSION}"
OutFile "${OUT_FILE}"
InstallDir "$PROGRAMFILES64\${APP_NAME}"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

Page directory
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles

Section "Install"
  SetOutPath "$INSTDIR"
  File /r "${APP_DIR}\*.*"
  CreateShortcut "$SMPROGRAMS\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}"
  CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}"
  WriteUninstaller "$INSTDIR\uninstall.exe"

  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "LiuMingHang"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE}"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" "$INSTDIR\uninstall.exe"
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  Delete "$SMPROGRAMS\${APP_NAME}.lnk"
  Delete "$DESKTOP\${APP_NAME}.lnk"
  RMDir /r "$INSTDIR"
  DeleteRegKey HKLM "${UNINST_KEY}"
SectionEnd
