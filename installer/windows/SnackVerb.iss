; SnackVerb Windows installer (Inno Setup 6).
; Build from the repo root after a Release build:
;   ISCC.exe /DBuildDir=<path to cmake build dir> installer\windows\SnackVerb.iss

#ifndef BuildDir
  #define BuildDir "..\..\build"
#endif
#include BuildDir + "\installer\version.iss"
#define Artefacts BuildDir + "\SnackVerb_artefacts\Release"

[Setup]
AppId={{6E0B7C1A-5D2E-4B8F-9C11-53A4C2F0BE71}
AppName=SnackVerb
AppVersion={#AppVersion}
AppPublisher=The Snack Pack
DefaultDirName={commonpf64}\The Snack Pack\SnackVerb
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=Output
OutputBaseFilename=SnackVerb-{#AppVersion}-Windows-x64-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
LicenseFile=..\..\LICENSE
UninstallDisplayName=SnackVerb

[Types]
Name: "full"; Description: "VST3 plug-in and standalone app"
Name: "custom"; Description: "Choose"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plug-in (for Ableton Live and other hosts)"; Types: full custom; Flags: fixed
Name: "standalone"; Description: "Standalone app"; Types: full

[Files]
Source: "{#Artefacts}\VST3\SnackVerb.vst3\*"; DestDir: "{commoncf64}\VST3\SnackVerb.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Artefacts}\Standalone\SnackVerb.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\SnackVerb"; Filename: "{app}\SnackVerb.exe"; Components: standalone

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\SnackVerb.vst3"
