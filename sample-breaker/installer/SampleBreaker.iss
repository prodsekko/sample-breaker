; Sample-Breaker installer (Inno Setup 6)
; Built by GitHub Actions. Paths are relative to this file.

#define AppName "Sample-Breaker"
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#define BuildDir "..\build\SampleBreaker_artefacts\Release"
#define Payload "..\payload"

[Setup]
AppId={{6C1B5E2A-3F0D-4C8E-9A57-5B1E2D7A9C31}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Sekko's Lab
DefaultDirName={commonpf64}\Sample-Breaker
DisableDirPage=yes
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=Sample-Breaker-{#AppVersion}-Windows-Setup
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\Sample-Breaker.exe

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "Crear un acceso directo en el escritorio (app independiente)"; Flags: unchecked

[Files]
; VST3 plugin bundle -> C:\Program Files\Common Files\VST3
Source: "{#BuildDir}\VST3\Sample-Breaker.vst3\*"; DestDir: "{commoncf64}\VST3\Sample-Breaker.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
; Standalone app, models and runtime -> C:\Program Files\Sample-Breaker
Source: "{#BuildDir}\Standalone\Sample-Breaker.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\models\*"; DestDir: "{app}\models"; Flags: ignoreversion
Source: "{#Payload}\runtime\*"; DestDir: "{app}\runtime"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Sample-Breaker"; Filename: "{app}\Sample-Breaker.exe"
Name: "{commondesktop}\Sample-Breaker"; Filename: "{app}\Sample-Breaker.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Sample-Breaker.exe"; Description: "Abrir Sample-Breaker ahora"; Flags: nowait postinstall skipifsilent unchecked

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Sample-Breaker.vst3"
