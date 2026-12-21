[Setup]
; New AppId for the Atlas name: an older "SearchBrowser" install stays listed in Apps until it is uninstalled.
AppId=Atlas
AppName=Atlas
AppVersion=0.2.0
AppPublisher=Atlas
DefaultDirName={autopf}\Atlas
DefaultGroupName=Atlas
OutputDir=out
OutputBaseFilename=Atlas-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog
SetupIconFile=resources\app.ico
UninstallDisplayIcon={app}\Atlas.exe
CloseApplications=yes
[Files]
Source: "dist-classic\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
[Icons]
Name: "{group}\Atlas"; Filename: "{app}\Atlas.exe"
Name: "{autodesktop}\Atlas"; Filename: "{app}\Atlas.exe"
[Run]
Filename: "{app}\Atlas.exe"; Description: "Launch Atlas"; Flags: nowait postinstall skipifsilent
