[Setup]
; Separate product: installs beside the classic Atlas and shares its data folder (%LOCALAPPDATA%\Atlas).
AppId=AtlasRedesign
AppName=Atlas Redesign
AppVersion=0.3.3
AppPublisher=Atlas
DefaultDirName={autopf}\Atlas Redesign
DefaultGroupName=Atlas
OutputDir=out
OutputBaseFilename=Atlas-Redesign-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog
SetupIconFile=resources\app.ico
UninstallDisplayIcon={app}\AtlasBrowser-Redesign.exe
UninstallDisplayName=Atlas Redesign
CloseApplications=yes
[Files]
Source: "dist-redesign\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
[Icons]
Name: "{group}\Atlas Redesign"; Filename: "{app}\AtlasBrowser-Redesign.exe"
Name: "{autodesktop}\Atlas Redesign"; Filename: "{app}\AtlasBrowser-Redesign.exe"
[Run]
Filename: "{app}\AtlasBrowser-Redesign.exe"; Description: "Launch Atlas Redesign"; Flags: nowait postinstall skipifsilent
; A staged update installs silently when Atlas next starts (/RELAUNCH): open Atlas again afterwards.
Filename: "{app}\AtlasBrowser-Redesign.exe"; Parameters: "--after-update"; Flags: nowait; Check: IsRelaunch
[Code]
function IsRelaunch(): Boolean;
var i: Integer;
begin
  Result := False;
  for i := 1 to ParamCount do
    if CompareText(ParamStr(i), '/RELAUNCH') = 0 then Result := True;
end;
