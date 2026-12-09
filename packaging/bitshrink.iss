; Instalatorul Windows (Inno Setup 6), construit de scripts/package.py dupa aplicatia C (scripts/build_app.py).
; Fara LZMA/Deflate nici aici: Compression=none (regula proiectului: fara Huffman nici la export).
; Instalare doar pentru utilizatorul curent, fara drepturi de administrator (ca si integrarea cu clic dreapta).

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef Root
  #define Root ".."
#endif

[Setup]
AppId={{6B1E3C2A-9F4D-4E7B-8A51-B175A2C0D7E3}
AppName=BitShrink
AppVersion={#AppVersion}
AppVerName=BitShrink {#AppVersion}
AppPublisher=UTM - Avram Alexandru, Bulai Constantin, Ivasenco Alex
DefaultDirName={localappdata}\Programs\BitShrink
DefaultGroupName=BitShrink
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
Compression=none
SolidCompression=no
OutputDir={#Root}\dist
OutputBaseFilename=BitShrink-{#AppVersion}-Setup-windows-x64
SetupIconFile={#Root}\build\icons\BitShrink.ico
UninstallDisplayIcon={app}\BitShrink.exe
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
ChangesAssociations=yes
CloseApplications=yes

[CustomMessages]
ShellMenu=Adaugă „Comprimă cu BitShrink” și „Dezarhivează cu BitShrink” în meniul de clic dreapta; arhivele .bshk se dezarhivează cu dublu-clic
DesktopIcon=Iconiță pe desktop
Launch=Pornește BitShrink

[Tasks]
Name: "shellmenu"; Description: "{cm:ShellMenu}"
Name: "desktopicon"; Description: "{cm:DesktopIcon}"; Flags: unchecked

[Files]
Source: "{#Root}\dist\BitShrink\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{userprograms}\BitShrink"; Filename: "{app}\BitShrink.exe"
Name: "{userdesktop}\BitShrink"; Filename: "{app}\BitShrink.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\BitShrink.exe"; Parameters: "--integreaza"; Tasks: shellmenu; Flags: runhidden waituntilterminated
Filename: "{app}\BitShrink.exe"; Description: "{cm:Launch}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\BitShrink.exe"; Parameters: "--dezintegreaza"; Flags: runhidden waituntilterminated; RunOnceId: "Dezintegreaza"
