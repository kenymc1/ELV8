; Inno Setup script for ELV8 (Windows 10/11, 64-bit).
; Build: iscc /DMyVersion=0.5.0 /DBuildDir=C:\path\to\build installer\windows\ELV8.iss

#ifndef MyVersion
  #define MyVersion "0.5.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build"
#endif
#define Art BuildDir + "\ELV8_artefacts\Release"

[Setup]
AppId={{A9CE1E16-A755-4A20-8CB1-3F6E4A7A2CEB}
AppName=ELV8
AppVersion={#MyVersion}
AppPublisher=McEastlandAudio
DefaultDirName={autopf}\McEastlandAudio\ELV8
DefaultGroupName=ELV8
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir={#BuildDir}\installer
OutputBaseFilename=ELV8-{#MyVersion}-windows
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=ELV8
SetupIconFile=..\..\Resources\icon\ELV8.ico
UninstallDisplayIcon={app}\ELV8.exe

[Types]
Name: "full"; Description: "VST3 plugin and standalone app"
Name: "custom"; Description: "Choose what to install"; Flags: iscustom

[Components]
Name: "vst3"; Description: "ELV8 VST3 instrument (for Ableton Live and most DAWs)"; Types: full custom; Flags: fixed
Name: "app";  Description: "ELV8 standalone app"; Types: full

[Tasks]
Name: "desktopicon"; Description: "Put an ELV8 icon on the desktop"; Components: app

[Files]
; VST3 bundles go in the shared VST3 folder every DAW scans: C:\Program Files\Common Files\VST3
Source: "{#Art}\VST3\ELV8.vst3\*"; DestDir: "{commoncf64}\VST3\ELV8.vst3"; Components: vst3; Flags: recursesubdirs ignoreversion
Source: "{#Art}\Standalone\ELV8.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion

[Icons]
Name: "{group}\ELV8"; Filename: "{app}\ELV8.exe"; Components: app
Name: "{autodesktop}\ELV8"; Filename: "{app}\ELV8.exe"; Components: app; Tasks: desktopicon
Name: "{group}\Uninstall ELV8"; Filename: "{uninstallexe}"

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\ELV8.vst3"
