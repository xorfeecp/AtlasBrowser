[Setup]
AppName=SearchBrowser
AppVersion=1.0
DefaultDirName={autopf}\SearchBrowser
DefaultGroupName=SearchBrowser
OutputDir=out
OutputBaseFilename=SearchBrowser-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog
SetupIconFile=resources\app.ico
UninstallDisplayIcon={app}\SearchBrowser.exe
[Files]
Source: "dist\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
[Icons]
Name: "{group}\SearchBrowser"; Filename: "{app}\SearchBrowser.exe"
Name: "{autodesktop}\SearchBrowser"; Filename: "{app}\SearchBrowser.exe"
[Run]
Filename: "{app}\SearchBrowser.exe"; Description: "Launch SearchBrowser"; Flags: nowait postinstall skipifsilent
