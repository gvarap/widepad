; WidePad installer. Installs for the current user only, so it needs no administrator rights.
Unicode true
!include "MUI2.nsh"
Name "WidePad"
OutFile "WidePad-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\WidePad"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText "WidePad 1.1"
VIProductVersion "1.1.0.0"
VIAddVersionKey "ProductName" "WidePad"
VIAddVersionKey "FileDescription" "WidePad installer"
VIAddVersionKey "FileVersion" "1.1.0.0"
VIAddVersionKey "LegalCopyright" ""
!define MUI_ICON "res/app.ico"
!define MUI_UNICON "res/app.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\WidePad.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Open WidePad"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!define UN "Software\Microsoft\Windows\CurrentVersion\Uninstall\WidePad"

Section "WidePad" MAIN
  SectionIn RO
  SetOutPath "$INSTDIR"
  ClearErrors
  File "WidePad.exe"
  IfErrors 0 +3
    MessageBox MB_OK|MB_ICONEXCLAMATION "Please close WidePad and run this again."
    Abort
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\WidePad.lnk" "$INSTDIR\WidePad.exe"
  ; offer WidePad under "Open with" and in Default apps for .rtf and .txt, without taking them over
  WriteRegStr HKCU "Software\Classes\WidePad.Document" "" "Document"
  WriteRegStr HKCU "Software\Classes\WidePad.Document\DefaultIcon" "" "$INSTDIR\WidePad.exe,0"
  WriteRegStr HKCU "Software\Classes\WidePad.Document\shell\open\command" "" '"$INSTDIR\WidePad.exe" "%1"'
  WriteRegStr HKCU "Software\Classes\.rtf\OpenWithProgids" "WidePad.Document" ""
  WriteRegStr HKCU "Software\Classes\.txt\OpenWithProgids" "WidePad.Document" ""
  WriteRegStr HKCU "Software\Classes\Applications\WidePad.exe\shell\open\command" "" '"$INSTDIR\WidePad.exe" "%1"'
  WriteRegStr HKCU "Software\Classes\Applications\WidePad.exe\SupportedTypes" ".rtf" ""
  WriteRegStr HKCU "Software\Classes\Applications\WidePad.exe\SupportedTypes" ".txt" ""
  WriteRegStr HKCU "Software\WidePad\Capabilities" "ApplicationName" "WidePad"
  WriteRegStr HKCU "Software\WidePad\Capabilities" "ApplicationDescription" "A small, fast rich text editor"
  WriteRegStr HKCU "Software\WidePad\Capabilities\FileAssociations" ".rtf" "WidePad.Document"
  WriteRegStr HKCU "Software\WidePad\Capabilities\FileAssociations" ".txt" "WidePad.Document"
  WriteRegStr HKCU "Software\RegisteredApplications" "WidePad" "Software\WidePad\Capabilities"
  WriteRegStr HKCU "${UN}" "DisplayName" "WidePad"
  WriteRegStr HKCU "${UN}" "DisplayVersion" "1.1"
  WriteRegStr HKCU "${UN}" "DisplayIcon" "$INSTDIR\WidePad.exe"
  WriteRegStr HKCU "${UN}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${UN}" "NoModify" 1
  WriteRegDWORD HKCU "${UN}" "NoRepair" 1
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

Section "Desktop shortcut" DESK
  CreateShortcut "$DESKTOP\WidePad.lnk" "$INSTDIR\WidePad.exe"
SectionEnd

Section "Uninstall"
  ClearErrors
  Delete "$INSTDIR\WidePad.exe"
  IfErrors 0 +3
    MessageBox MB_OK|MB_ICONEXCLAMATION "Please close WidePad and run this again."
    Abort
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\WidePad.lnk"
  Delete "$DESKTOP\WidePad.lnk"
  DeleteRegKey HKCU "Software\Classes\WidePad.Document"
  DeleteRegValue HKCU "Software\Classes\.rtf\OpenWithProgids" "WidePad.Document"
  DeleteRegValue HKCU "Software\Classes\.txt\OpenWithProgids" "WidePad.Document"
  DeleteRegKey HKCU "Software\Classes\Applications\WidePad.exe"
  DeleteRegValue HKCU "Software\RegisteredApplications" "WidePad"
  DeleteRegKey HKCU "Software\WidePad"
  DeleteRegKey HKCU "${UN}"
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd
