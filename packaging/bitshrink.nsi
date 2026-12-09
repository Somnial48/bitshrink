; Instalatorul Windows construit cu NSIS (merge si de pe macOS/Linux: makensis), de scripts/package.py --windows.
; Face acelasi lucru ca packaging/bitshrink.iss (Inno Setup, folosit pe Windows si in CI):
;   - instalare doar pentru utilizatorul curent, fara drepturi de administrator;
;   - FARA comprimare (SetCompress off): regula proiectului, fara Huffman/Deflate/LZMA nici in pachete;
;   - optional: clic dreapta „Comprima / Dezarhiveaza cu BitShrink” + asocierea .bshk (BitShrink.exe --integreaza);
;   - dezinstalare din Setari -> Aplicatii, care scoate si integrarea (--dezintegreaza).

Unicode true
SetCompress off
ManifestDPIAware true
RequestExecutionLevel user

!ifndef VERSION
  !define VERSION "0.0.0"
!endif
!ifndef ROOT
  !define ROOT ".."
!endif
!define APP "BitShrink"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\BitShrink"

Name "${APP} ${VERSION}"
OutFile "${ROOT}/dist/BitShrink-${VERSION}-Setup-windows-x64.exe"
InstallDir "$LOCALAPPDATA\Programs\BitShrink"
InstallDirRegKey HKCU "${UNINST_KEY}" "InstallLocation"
BrandingText "BitShrink ${VERSION} - UTM"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "BitShrink"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "Instalatorul BitShrink"
VIAddVersionKey "CompanyName" "UTM - Avram Alexandru, Bulai Constantin, Ivasenco Alex"
VIAddVersionKey "LegalCopyright" "UTM"

!include "MUI2.nsh"
!include "x64.nsh"

!define MUI_ICON "${ROOT}/build/icons/BitShrink.ico"
!define MUI_UNICON "${ROOT}/build/icons/BitShrink.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\BitShrink.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Pornește BitShrink"
!define MUI_COMPONENTSPAGE_NODESC

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Romanian"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "BitShrink are nevoie de Windows pe 64 de biți (x64)."
    Abort
  ${EndIf}
FunctionEnd

Section "BitShrink (obligatoriu)" SecApp
  SectionIn RO
  ; o versiune deschisa ar bloca fisierele: se inchide inainte de copiere
  nsExec::Exec 'taskkill /IM BitShrink.exe /F'
  SetOutPath "$INSTDIR"
  File "${ROOT}/dist/BitShrink/BitShrink.exe"
  File "${ROOT}/dist/BitShrink/WebView2Loader.dll"
  WriteUninstaller "$INSTDIR\Dezinstaleaza.exe"

  CreateShortcut "$SMPROGRAMS\BitShrink.lnk" "$INSTDIR\BitShrink.exe"

  WriteRegStr HKCU "${UNINST_KEY}" "DisplayName" "BitShrink"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINST_KEY}" "Publisher" "UTM - Avram Alexandru, Bulai Constantin, Ivasenco Alex"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\BitShrink.exe"
  WriteRegStr HKCU "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Dezinstaleaza.exe"'
  WriteRegStr HKCU "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\Dezinstaleaza.exe" /S'
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoRepair" 1
SectionEnd

Section "Clic dreapta: „Comprimă / Dezarhivează cu BitShrink” și dublu-clic pe .bshk" SecShell
  ExecWait '"$INSTDIR\BitShrink.exe" --integreaza'
SectionEnd

Section /o "Iconiță pe desktop" SecDesktop
  CreateShortcut "$DESKTOP\BitShrink.lnk" "$INSTDIR\BitShrink.exe"
SectionEnd

Section "Uninstall"
  nsExec::Exec 'taskkill /IM BitShrink.exe /F'
  ExecWait '"$INSTDIR\BitShrink.exe" --dezintegreaza'
  Delete "$SMPROGRAMS\BitShrink.lnk"
  Delete "$DESKTOP\BitShrink.lnk"
  Delete "$INSTDIR\BitShrink.exe"
  Delete "$INSTDIR\WebView2Loader.dll"
  Delete "$INSTDIR\Dezinstaleaza.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "${UNINST_KEY}"
SectionEnd
