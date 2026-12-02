; Inno Setup script for Alpha XClip (VST3, Windows x64)
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\build\AlphaXClip_artefacts\Release\VST3"
#endif

[Setup]
AppId={{6C1F5E0B-2A4D-4C8E-9B1A-5E3D0A7C1F01}
AppName=Alpha XClip
AppVersion={#AppVersion}
AppPublisher=Alpha
AppPublisherURL=https://github.com/djfabiobachata/Alpha-XClip
DefaultDirName={commoncf64}\VST3
DisableDirPage=no
DirExistsWarning=no
DisableProgramGroupPage=yes
Uninstallable=yes
UninstallFilesDir={commonappdata}\Alpha\Alpha XClip\Uninstall
OutputBaseFilename=Alpha-XClip-v{#AppVersion}-Windows-Setup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Files]
Source: "{#SourceDir}\Alpha XClip.vst3\*"; DestDir: "{app}\Alpha XClip.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{app}\Alpha XClip.vst3"
