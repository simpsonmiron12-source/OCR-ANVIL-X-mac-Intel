#ifndef Dist
  #error "Pass /DDist=absolute_path_to_dist_folder"
#endif
#ifndef Version
  #define Version "0.17.7"
#endif
[Setup]
AppId={{7EA4385F-037E-4AA9-9250-5B01F2C97753}
AppName=OCR ANVIL X
AppVersion={#Version}
AppPublisher=OCR Audio
DefaultDirName={autopf}\OCR Audio\ANVIL X
DefaultGroupName=OCR Audio
OutputDir={#Dist}\Installer
OutputBaseFilename=OCR_ANVIL_X_Setup_v{#Version}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin
UninstallDisplayIcon={app}\OCR ANVIL X.exe

[Files]
Source: "{#Dist}\VST3\OCR ANVIL X.vst3\*"; DestDir: "{commoncf64}\VST3\OCR ANVIL X.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion; Components: vst3
Source: "{#Dist}\Standalone\OCR ANVIL X.exe"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone

[Components]
Name: "vst3"; Description: "VST3 plugin (FL Studio, Ableton, Reaper, Cubase, etc.)"; Types: full compact custom
Name: "standalone"; Description: "Standalone executable"; Types: full custom

[Icons]
Name: "{group}\OCR ANVIL X"; Filename: "{app}\OCR ANVIL X.exe"; Components: standalone
