; Euler Whiteboard — установщик для Windows (NSIS).
; Запускайте через scripts/package-win.ps1 (он выполняет windeployqt и makensis).
; Пути в этом файле относительны к каталогу packaging/windows.

Unicode true
SetCompressor /SOLID lzma

Name "Euler Whiteboard 0.9.0"
OutFile "../../build/release/dist/EulerWhiteboard-0.9.0-setup.exe"
InstallDir "$PROGRAMFILES64/EulerWhiteboard"
InstallDirRegKey HKLM "Software/EulerWhiteboard" "InstallDir"
RequestExecutionLevel admin

Page directory
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles

Section "Euler Whiteboard"
  SetOutPath "$INSTDIR"
  File /r "../../build/release/*.*"

  CreateDirectory "$SMPROGRAMS/Euler Whiteboard"
  CreateShortcut "$SMPROGRAMS/Euler Whiteboard/Euler Whiteboard.lnk" "$INSTDIR/euler.exe"
  CreateShortcut "$DESKTOP/Euler Whiteboard.lnk" "$INSTDIR/euler.exe"

  WriteRegStr HKLM "Software/EulerWhiteboard" "InstallDir" "$INSTDIR"
  WriteUninstaller "$INSTDIR/uninstall.exe"
SectionEnd

Section "Uninstall"
  Delete "$DESKTOP/Euler Whiteboard.lnk"
  Delete "$SMPROGRAMS/Euler Whiteboard/Euler Whiteboard.lnk"
  RMDir "$SMPROGRAMS/Euler Whiteboard"
  RMDir /r "$INSTDIR"
  DeleteRegKey HKLM "Software/EulerWhiteboard"
SectionEnd
