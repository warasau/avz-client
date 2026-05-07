[Setup]
AppName=AVZ Protection
AppVersion=1.0
AppPublisher=avz-project
DefaultDirName={autopf}\AVZ Protection
DefaultGroupName=AVZ Protection
OutputDir=build\installer
OutputBaseFilename=AVZ_Setup
Compression=lzma
SolidCompression=yes
PrivilegesRequired=admin

[Files]
Source: "build\Release\avz-client.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "build\Release\avz-service.exe"; DestDir: "{app}"; Flags: ignoreversion

[Dirs]
Name: "{commonappdata}\AVZ Protection\Logs"; Permissions: authusers-modify

[Icons]
Name: "{group}\AVZ Client"; Filename: "{app}\avz-client.exe"
Name: "{group}\Uninstall AVZ"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\avz-service.exe"; Parameters: "--install"; Flags: runhidden waituntilterminated
Filename: "{app}\avz-client.exe"; Flags: nowait postinstall; Description: "Launch AVZ Client"

[UninstallRun]
Filename: "{sys}\taskkill.exe"; Parameters: "/F /IM avz-client.exe"; Flags: runhidden waituntilterminated
Filename: "{sys}\net.exe"; Parameters: "stop avz-service"; Flags: runhidden waituntilterminated
Filename: "{sys}\sc.exe"; Parameters: "delete avz-service"; Flags: runhidden waituntilterminated
Filename: "{sys}\taskkill.exe"; Parameters: "/F /IM avz-service.exe"; Flags: runhidden waituntilterminated

[UninstallDelete]
Type: filesandordirs; Name: "{app}"
Type: filesandordirs; Name: "{commonappdata}\AVZ Protection"

