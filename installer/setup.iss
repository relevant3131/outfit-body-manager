; Outfit & Body Manager - setup wizard (Inno Setup 6). scripts\build_release.ps1 compiles it into
; OutfitBodyManager-<version>-Setup.exe: it puts the tool in %LOCALAPPDATA%\Programs\Outfit & Body Manager (no admin
; rights), then runs install.bat, which installs into the game. Uninstall (Settings > Apps) runs uninstall.bat first.
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\dist\OutfitBodyManager"
#endif

[Setup]
AppId={{7C1E9B52-3F0A-4C1B-9E55-0B8F0D6A2E31}
AppName=Outfit & Body Manager
AppVersion={#AppVersion}
AppVerName=Outfit & Body Manager {#AppVersion}
AppPublisher=Flock
AppPublisherURL=https://github.com/relevant3131/outfit-body-manager
AppSupportURL=https://discord.gg/kd5SGZCt8M
AppUpdatesURL=https://github.com/relevant3131/outfit-body-manager/releases
DefaultDirName={localappdata}\Programs\Outfit & Body Manager
DefaultGroupName=Outfit & Body Manager
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir=..\dist
OutputBaseFilename=OutfitBodyManager-{#AppVersion}-Setup
SetupIconFile=..\assets\icon.ico
UninstallDisplayIcon={app}\OutfitBodyManager.exe
UninstallDisplayName=Outfit & Body Manager
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
LicenseFile=..\LICENSE
CloseApplications=yes

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Outfit & Body Manager"; Filename: "{app}\OutfitBodyManager.exe"
Name: "{group}\Update Outfit & Body Manager"; Filename: "{app}\update.bat"; WorkingDir: "{app}"
Name: "{group}\Install into the game again"; Filename: "{app}\install.bat"; WorkingDir: "{app}"

[Run]
Filename: "{cmd}"; Parameters: "/c ""{app}\install.bat"""; WorkingDir: "{app}"; Description: "Install into my game now (finds your emulator's mods folder)"; Flags: postinstall waituntilterminated

[UninstallRun]
Filename: "{cmd}"; Parameters: "/c ""{app}\uninstall.bat"""; WorkingDir: "{app}"; RunOnceId: "RemoveFromGame"; Flags: waituntilterminated
