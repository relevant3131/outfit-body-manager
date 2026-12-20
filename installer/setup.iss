; Outfit & Body Manager - setup wizard (Inno Setup 6). scripts\build_release.ps1 compiles it into
; OutfitBodyManager-<version>-Setup.exe. 1.1.3: its first page asks for the mods folder your runner loads mods from (and
; checks it), before anything is installed. Then it puts the tool in %LOCALAPPDATA%\Programs\OutfitBodyManager (no admin
; rights) and runs install.bat with that folder, which puts the menu (and ViceHook, if it's missing and you say yes)
; there and nowhere else. Uninstall (Settings > Apps) runs uninstall.bat first.
#ifndef AppVersion
  #define AppVersion "1.1.3"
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
; The page after the mods folder: ViceHook is needed, and the install offers to get it.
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
; Always, into the mods folder picked on the first page (cmd /c "..." keeps the quoted paths whole).
Filename: "{cmd}"; Parameters: "/c """"{app}\install.bat"" /fromsetup /mods ""{code:ModsDir}"""""; WorkingDir: "{app}"; StatusMsg: "Installing the in-game menu into your mods folder..."; Flags: waituntilterminated
Filename: "{app}\OutfitBodyManager.exe"; Description: "Open Outfit & Body Manager"; Flags: postinstall nowait skipifsilent

[UninstallRun]
Filename: "{cmd}"; Parameters: "/c ""{app}\uninstall.bat"""; WorkingDir: "{app}"; RunOnceId: "RemoveFromGame"; Flags: waituntilterminated

[Code]
var
  ModsPage: TInputDirWizardPage;

// Signs that DIR is the mods folder a runner loads: ViceHook.dll, this menu, or other .asi mods in it.
function LooksLikeMods(Dir: String): Boolean;
var
  R: TFindRec;
begin
  Dir := AddBackslash(Dir);
  Result := FileExists(Dir + 'ViceHook.dll') or FileExists(Dir + 'OutfitBodyManager.asi');
  if not Result and FindFirst(Dir + '*.asi', R) then begin
    Result := True;
    FindClose(R);
  end;
end;

// The best guess: where the game loaded the menu from last time, else a runner's mods folder with ViceHook in it.
function GuessMods(): String;
var
  Lines: TArrayOfString;
  Line, Cand: String;
  P, I: Integer;
  Runners: array[0..3] of String;
begin
  Result := '';
  if LoadStringsFromFile(ExpandConstant('{localappdata}\OutfitBodyManager\loaded.txt'), Lines) and (GetArrayLength(Lines) > 0) then begin
    Line := Lines[0];
    P := Pos('|', Line);
    if P > 0 then Line := Copy(Line, 1, P - 1);
    Cand := ExtractFileDir(Line);
    if DirExists(Cand) then begin
      Result := Cand;
      exit;
    end;
  end;
  Runners[0] := 'victory'; Runners[1] := 'darner'; Runners[2] := 'larp'; Runners[3] := 'VODKA';
  for I := 0 to 3 do begin
    Cand := ExpandConstant('{localappdata}\') + Runners[I] + '\mods';
    if FileExists(Cand + '\ViceHook.dll') then begin
      Result := Cand;
      exit;
    end;
  end;
  for I := 0 to 3 do begin
    Cand := ExpandConstant('{localappdata}\') + Runners[I] + '\mods';
    if DirExists(Cand) then begin
      Result := Cand;
      exit;
    end;
  end;
end;

procedure InitializeWizard();
begin
  ModsPage := CreateInputDirPage(wpWelcome, 'Your mods folder', 'Where does your runner load mods from?',
    'Pick the mods folder your runner (VIctory, Darner, LARP, VODKA...) loads your mods from: the one with ViceHook.dll ' +
    'and your other .asi mods in it.' + #13#10#13#10 +
    'The in-game menu goes in there, and nowhere else. If ViceHook isn''t in it yet, you''re offered ViceHook too, ' +
    'into the same folder.', False, '');
  ModsPage.Add('Mods folder:');
  ModsPage.Values[0] := GuessMods();
end;

function SameDir(A, B: String): Boolean;
begin
  Result := (B <> '') and (CompareText(RemoveBackslashUnlessRoot(A), RemoveBackslashUnlessRoot(B)) = 0);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  D: String;
begin
  Result := True;
  if CurPageID <> ModsPage.ID then exit;
  D := RemoveBackslashUnlessRoot(Trim(ModsPage.Values[0]));
  if (D = '') or not DirExists(D) then begin
    MsgBox('Pick your mods folder: the folder has to exist.', mbError, MB_OK);
    Result := False;
    exit;
  end;
  // The runner's own folder picked: its mods folder is the one.
  if not LooksLikeMods(D) and DirExists(D + '\mods') then begin
    D := D + '\mods';
    ModsPage.Values[0] := D;
  end;
  if (Length(D) <= 3) or SameDir(D, ExpandConstant('{userdesktop}')) or SameDir(D, ExpandConstant('{userdocs}')) or
     SameDir(D, ExpandConstant('{localappdata}')) or SameDir(D, ExpandConstant('{userappdata}')) or
     SameDir(D, ExpandConstant('{commonpf}')) or SameDir(D, ExpandConstant('{win}')) or SameDir(D, GetEnv('USERPROFILE')) or
     SameDir(D, AddBackslash(GetEnv('USERPROFILE')) + 'Downloads') or
     (FileExists(AddBackslash(D) + 'install.bat') and FileExists(AddBackslash(D) + 'OutfitBodyManager.exe')) then begin
    MsgBox('That can''t be your mods folder. Pick the mods folder your runner loads your mods from.', mbError, MB_OK);
    Result := False;
    exit;
  end;
  if not LooksLikeMods(D) then
    Result := MsgBox(D + #13#10#13#10 + 'This folder has no ViceHook.dll and no other mods (.asi) in it. The game only loads the ' +
      'menu from the mods folder your runner uses.' + #13#10#13#10 + 'Use this folder anyway?', mbConfirmation, MB_YESNO) = IDYES;
end;

function ModsDir(Param: String): String;
begin
  Result := RemoveBackslashUnlessRoot(Trim(ModsPage.Values[0]));
end;
