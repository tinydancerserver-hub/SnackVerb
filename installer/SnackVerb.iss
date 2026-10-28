; Inno Setup 6.3+ script for the SnackVerb Windows x64 installer.
;
; Build the Release VST3 first, then from the repo root:
;   iscc installer\SnackVerb.iss
; Paths and version can be overridden, e.g. /DVst3Bundle=C:\path\SnackVerb.vst3 /DAppVersion=1.2.3

#ifndef AppVersion
  #if FileExists(AddBackslash(SourcePath) + "..\build\installer\version.iss")
    #include "..\build\installer\version.iss"
  #else
    #define AppVersion "0.0.0-dev"
  #endif
#endif
#ifndef Vst3Bundle
  #define Vst3Bundle "..\build\SnackVerb_artefacts\Release\VST3\SnackVerb.vst3"
#endif
#ifndef PresetDir
  #define PresetDir "..\Presets\Factory"
#endif
#ifndef FontDir
  #define FontDir "..\Assets\fonts"
#endif
#ifndef OutputDir
  #define OutputDir "Output"
#endif

[Setup]
AppId={{E9D5666E-1883-4DD6-8E29-A8601457FF17}
AppName=SnackVerb
AppVersion={#AppVersion}
AppVerName=SnackVerb {#AppVersion}
AppPublisher=The Snack Pack
; {app} is the VST3 folder; the bundle goes into {app}\SnackVerb.vst3.
DefaultDirName={commoncf64}\VST3
AppendDefaultDirName=no
DisableDirPage=no
DirExistsWarning=no
UsePreviousAppDir=yes
DisableProgramGroupPage=yes
; Keep unins000.exe out of the shared VST3 folder.
UninstallFilesDir={commonpf64}\The Snack Pack\SnackVerb
UninstallDisplayName=SnackVerb {#AppVersion} (VST3)
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
; Factory presets go to the installing user's Documents folder.
UsedUserAreasWarning=no
OutputDir={#OutputDir}
OutputBaseFilename=SnackVerb-{#AppVersion}-Windows-x64-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Messages]
SelectDirLabel3=Setup will install the SnackVerb.vst3 plug-in into this VST3 folder. Ableton Live scans C:\Program Files\Common Files\VST3 by default; if you choose another folder, add it in Live under Preferences > Plug-Ins.
SelectDirBrowseLabel=To continue, click Next. To use a different VST3 folder, click Browse.

[Files]
Source: "{#Vst3Bundle}\*"; DestDir: "{app}\SnackVerb.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#PresetDir}\*.xml"; DestDir: "{userdocs}\SnackVerb\Presets\Factory"; Flags: ignoreversion
; Licences for the fonts embedded in the editor.
Source: "{#FontDir}\*.txt"; DestDir: "{commonpf64}\The Snack Pack\SnackVerb\Licences"; Flags: ignoreversion

[Dirs]
; User presets live here; the uninstaller leaves the folder if it holds user presets.
Name: "{userdocs}\SnackVerb\Presets"

[UninstallDelete]
Type: dirifempty; Name: "{app}\SnackVerb.vst3"
Type: dirifempty; Name: "{commonpf64}\The Snack Pack"
