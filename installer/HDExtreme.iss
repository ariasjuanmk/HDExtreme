; Instalador de HD Extreme para Windows (Inno Setup 6)
#define AppVersion "0.1.0"

[Setup]
AppId={{6B0E8B2A-5C1D-4F7E-9C11-7A0D3E2B9F10}
AppName=HD Extreme
AppVersion={#AppVersion}
AppPublisher=HD Extreme (código abierto)
DefaultDirName={autopf}\HD Extreme
DefaultGroupName=HD Extreme
OutputDir=..\dist
OutputBaseFilename=HDExtreme-Windows-Instalador
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
LicenseFile=..\LICENSE
UninstallDisplayIcon={app}\HD Extreme.exe
WizardStyle=modern

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "Crear un acceso directo en el escritorio"; Flags: checkedonce
Name: "vst3"; Description: "Instalar el plugin VST3 (para Reaper, Cubase, etc.)"; Flags: checkedonce

[Files]
Source: "..\dist\HDExtreme\HD Extreme.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\dist\HDExtreme\LEEME.txt"; DestDir: "{app}"; Flags: ignoreversion isreadme
Source: "..\dist\HDExtreme\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\dist\HDExtreme\HD Extreme.vst3\*"; DestDir: "{commoncf64}\VST3\HD Extreme.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Tasks: vst3

[Icons]
Name: "{group}\HD Extreme"; Filename: "{app}\HD Extreme.exe"
Name: "{group}\Desinstalar HD Extreme"; Filename: "{uninstallexe}"
Name: "{autodesktop}\HD Extreme"; Filename: "{app}\HD Extreme.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\HD Extreme.exe"; Description: "Abrir HD Extreme ahora"; Flags: nowait postinstall skipifsilent
