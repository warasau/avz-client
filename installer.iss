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

[Dirs]
; Создаем папку для логов с правами для всех пользователей
Name: "{commonappdata}\AVZ Protection\Logs"; Permissions: authusers-modify
; Создаем папки для баз (Служба работает от SYSTEM, поэтому ей хватит стандартных прав)
Name: "{commonappdata}\AVZ Protection\Bases\Default"
Name: "{commonappdata}\AVZ Protection\Bases\Current"
Name: "{commonappdata}\AVZ Protection\Bases\Backup"

[Files]
; Исполняемые файлы программы
Source: "build\Release\avz-client.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "build\Release\avz-service.exe"; DestDir: "{app}"; Flags: ignoreversion
; Берем файлы из папки default_bases
Source: "default_bases\manifest.bin"; DestDir: "{commonappdata}\AVZ Protection\Bases\Default"; Flags: ignoreversion
Source: "default_bases\data.bin"; DestDir: "{commonappdata}\AVZ Protection\Bases\Default"; Flags: ignoreversion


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
