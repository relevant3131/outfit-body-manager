; Outfit & Body Manager - setup wizard (Inno Setup 6). scripts\build_release.ps1 compiles it into
; OutfitBodyManager-<version>-Setup.exe: it puts the tool in %LOCALAPPDATA%\Programs\OutfitBodyManager (no admin
; rights), then runs install.bat, which installs into the game. Uninstall (Settings > Apps) runs uninstall.bat first.
#ifndef AppVersion
  #define AppVersion "2.0.0"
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
; No "&" or spaces in the folder: Windows scripts (install.bat) can't always cope with them.
DefaultDirName={localappdata}\Programs\OutfitBodyManager
UsePreviousAppDir=no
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
; The page before installing: ViceHook is needed, and where to get it.
InfoBeforeFile=BEFORE-YOU-INSTALL.txt
CloseApplications=yes

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Outfit & Body Manager"; Filename: "{app}\OutfitBodyManager.exe"
Name: "{group}\Update Outfit & Body Manager"; Filename: "{app}\update.bat"; WorkingDir: "{app}"
Name: "{group}\Install into the game again"; Filename: "{app}\install.bat"; WorkingDir: "{app}"

Name: "{autodesktop}\Outfit & Body Manager"; Filename: "{app}\OutfitBodyManager.exe"; Tasks: desktopicon

[Run]
Filename: "{cmd}"; Parameters: "/c ""{app}\install.bat"" /fromsetup"; WorkingDir: "{app}"; Description: "Install into my game now (finds your emulator's mods folder)"; Flags: postinstall waituntilterminated
Filename: "{app}\OutfitBodyManager.exe"; Description: "Open Outfit & Body Manager"; Flags: postinstall nowait skipifsilent
Filename: "https://github.com/0x000NULL/vicehook/releases/latest"; Description: "Open the ViceHook download page (needed if you don't have ViceHook yet)"; Flags: postinstall shellexec nowait skipifsilent unchecked

[UninstallRun]
Filename: "{cmd}"; Parameters: "/c ""{app}\uninstall.bat"""; WorkingDir: "{app}"; RunOnceId: "RemoveFromGame"; Flags: waituntilterminated
