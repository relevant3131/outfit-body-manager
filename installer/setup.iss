; SolaceVI - setup wizard (Inno Setup 6). scripts\build_release.ps1 compiles it into
; SolaceVI-<version>-Setup.exe. 1.1.3: its first page asks for the mods folder your runner loads mods from (and
; checks it), before anything is installed. Then it puts the tool in %LOCALAPPDATA%\Programs\SolaceVI (no admin
; rights) and runs install.bat with that folder, which puts the menu (and ViceHook, if it's missing and you say yes)
; there and nowhere else. Uninstall (Settings > Apps) runs uninstall.bat first.
#ifndef AppVersion
  #define AppVersion "1.2.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\dist\SolaceVI"
#endif

[Setup]
AppId={{7C1E9B52-3F0A-4C1B-9E55-0B8F0D6A2E31}
AppName=SolaceVI
AppVersion={#AppVersion}
AppVerName=SolaceVI {#AppVersion}
AppPublisher=SolaceVI
AppPublisherURL=https://github.com/relevant3131/outfit-body-manager
AppSupportURL=https://discord.gg/kd5SGZCt8M
AppUpdatesURL=https://github.com/relevant3131/outfit-body-manager/releases
; No "&" or spaces in the folder: Windows scripts (install.bat) can't always cope with them.
DefaultDirName={localappdata}\Programs\SolaceVI
UsePreviousAppDir=no
DefaultGroupName=SolaceVI
UsePreviousGroup=no
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir=..\dist
OutputBaseFilename=SolaceVI-{#AppVersion}-Setup
SetupIconFile=..\assets\icon.ico
UninstallDisplayIcon={app}\SolaceVI.exe
UninstallDisplayName=SolaceVI
Compression=lzma2/max
SolidCompression=yes
; 2.0.0: the app's look, with Inno Setup's own means (6.7 and newer). Only the paint: pages, choices and what's installed are as before.
WizardStyle=modern dark hidebevels
WizardBackColor=#1b0d3b
WizardBackImageFile=look\back-596.png,look\back-994.png
; The lettering on the last page and the icon (tools/promo/make_setup_pictures.py), a few sizes for Windows' scalings.
WizardImageFile=look\tall-202.png,look\tall-269.png,look\tall-336.png,look\tall-430.png,look\tall-551.png
WizardSmallImageFile=look\small-58.png,look\small-77.png,look\small-97.png,look\small-116.png,look\small-124.png,look\small-143.png,look\small-159.png
LicenseFile=..\LICENSE
; The page after the mods folder: ViceHook is needed, and the install offers to get it.
InfoBeforeFile=BEFORE-YOU-INSTALL.txt
CloseApplications=yes

; Sora, for this program alone (InitializeSetup). Where it isn't there, as in the uninstaller, Inno Setup takes Segoe UI.
[LangOptions]
DialogFontName=Sora Medium
WelcomeFontName=Sora
WelcomeFontSize=14

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"

; 2.0.0: up to 1.4.4 the tool had another name, and its folder too. The same AppId makes this the same program to Windows; what that
; folder held is taken out here (nothing in it is the player's: saves are in the mods folder), and anything unknown in it is left.
[InstallDelete]
Type: filesandordirs; Name: "{code:OldDir}\_internal"
Type: filesandordirs; Name: "{code:OldDir}\licenses"
Type: filesandordirs; Name: "{code:OldDir}\vicehook"
Type: files; Name: "{code:OldDir}\OutfitBodyManager.exe"
Type: files; Name: "{code:OldDir}\OutfitBodyManager.asi"
Type: files; Name: "{code:OldDir}\SolaceVI.exe"
Type: files; Name: "{code:OldDir}\SolaceVI.asi"
Type: files; Name: "{code:OldDir}\unins000.exe"
Type: files; Name: "{code:OldDir}\unins000.dat"
Type: files; Name: "{code:OldDir}\unins000.msg"
Type: files; Name: "{code:OldDir}\install.bat"
Type: files; Name: "{code:OldDir}\update.bat"
Type: files; Name: "{code:OldDir}\uninstall.bat"
Type: files; Name: "{code:OldDir}\install.sh"
Type: files; Name: "{userdesktop}\Outfit & Body Manager.lnk"; Tasks: desktopicon
Type: files; Name: "{code:OldDir}\choose_mods.ps1"
Type: files; Name: "{code:OldDir}\tidy_installs.ps1"
Type: files; Name: "{code:OldDir}\carry_over.ps1"
Type: files; Name: "{code:OldDir}\get_vicehook.ps1"
Type: files; Name: "{code:OldDir}\runners.py"
Type: files; Name: "{code:OldDir}\runners.json"
Type: files; Name: "{code:OldDir}\update.cfg"
Type: files; Name: "{code:OldDir}\version.txt"
Type: files; Name: "{code:OldDir}\README.txt"
Type: files; Name: "{code:OldDir}\LINUX.txt"
Type: files; Name: "{code:OldDir}\BEFORE-YOU-INSTALL.txt"
Type: files; Name: "{code:OldDir}\CHANGELOG.md"
Type: dirifempty; Name: "{code:OldDir}"
Type: files; Name: "{userprograms}\Outfit & Body Manager\*.lnk"
Type: dirifempty; Name: "{userprograms}\Outfit & Body Manager"

[Files]
Source: "..\menu\assets\Sora-Medium.ttf"; Flags: dontcopy
Source: "..\menu\assets\Sora-Bold.ttf"; Flags: dontcopy
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\SolaceVI"; Filename: "{app}\SolaceVI.exe"
Name: "{group}\Update SolaceVI"; Filename: "{app}\update.bat"; WorkingDir: "{app}"
Name: "{group}\Install into the game again"; Filename: "{app}\install.bat"; WorkingDir: "{app}"

Name: "{autodesktop}\SolaceVI"; Filename: "{app}\SolaceVI.exe"; Tasks: desktopicon

[Run]
; Always, into the mods folder picked on the first page (cmd /c "..." keeps the quoted paths whole).
Filename: "{cmd}"; Parameters: "/c """"{app}\install.bat"" /fromsetup /mods ""{code:ModsDir}"""""; WorkingDir: "{app}"; StatusMsg: "Installing the in-game menu into your mods folder..."; Flags: waituntilterminated
Filename: "{app}\SolaceVI.exe"; Description: "Open SolaceVI"; Flags: postinstall nowait skipifsilent

[UninstallRun]
Filename: "{cmd}"; Parameters: "/c ""{app}\uninstall.bat"""; WorkingDir: "{app}"; RunOnceId: "RemoveFromGame"; Flags: waituntilterminated

[Code]
function AddFontResourceEx(Name: String; Flags, Reserved: Cardinal): Integer; external 'AddFontResourceExW@gdi32.dll stdcall';
function DwmSetWindowAttribute(Wnd: HWND; What: Cardinal; var Value: Cardinal; Size: Cardinal): Integer; external 'DwmSetWindowAttribute@dwmapi.dll stdcall delayload';

// Sora for Setup's own windows: nothing is installed. Setup goes on without it when it can't be loaded.
function InitializeSetup(): Boolean;
begin
  Result := True;
  try
    ExtractTemporaryFile('Sora-Medium.ttf');
    ExtractTemporaryFile('Sora-Bold.ttf');
    AddFontResourceEx(ExpandConstant('{tmp}\Sora-Medium.ttf'), $10, 0);
    AddFontResourceEx(ExpandConstant('{tmp}\Sora-Bold.ttf'), $10, 0);
  except
    Log('Sora could not be loaded');
  end;
end;

// The title bar in the app's purple (Windows 11; older ones keep their dark one).
procedure PaintBar(What, Colour: Cardinal);
begin
  DwmSetWindowAttribute(WizardForm.Handle, What, Colour, 4);
end;

var
  ModsPage: TInputDirWizardPage;

// The folder a version with the old name is in: the one Windows' list has for it, else where Setup.exe used to put it. Never this one.
function OldDir(Param: String): String;
begin
  if not RegQueryStringValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{7C1E9B52-3F0A-4C1B-9E55-0B8F0D6A2E31}_is1', 'InstallLocation', Result) or
     not FileExists(AddBackslash(Result) + 'install.bat') or not FileExists(AddBackslash(Result) + 'update.cfg') then
    Result := ExpandConstant('{localappdata}\Programs\OutfitBodyManager');
  Result := RemoveBackslashUnlessRoot(Result);
  if CompareText(Result, RemoveBackslashUnlessRoot(ExpandConstant('{app}'))) = 0 then
    Result := ExpandConstant('{tmp}\none');
end;

// Signs that DIR is the mods folder a runner loads: ViceHook.dll, this menu, or other .asi mods in it.
function LooksLikeMods(Dir: String): Boolean;
var
  R: TFindRec;
begin
  Dir := AddBackslash(Dir);
  Result := FileExists(Dir + 'ViceHook.dll') or FileExists(Dir + 'SolaceVI.asi') or FileExists(Dir + 'OutfitBodyManager.asi');
  if not Result and FindFirst(Dir + '*.asi', R) then begin
    Result := True;
    FindClose(R);
  end;
end;

// 2.0.1: a runner's program in this folder (install.bat looks for more of them, see runners.json).
function HasRunner(Dir: String): Boolean;
begin
  Dir := AddBackslash(Dir);
  Result := FileExists(Dir + 'vodka-continued.exe') or FileExists(Dir + 'vodka.exe') or FileExists(Dir + 'larp-launcher.exe') or
    FileExists(Dir + 'larp.exe') or FileExists(Dir + 'victory.exe') or FileExists(Dir + 'darner.exe');
end;

// The best guess: where the game loaded the menu from last time, else a runner's mods folder with ViceHook in it.
function GuessMods(): String;
var
  Lines: TArrayOfString;
  Line, Cand: String;
  P, I: Integer;
  Runners: array[0..4] of String;
begin
  Result := '';
  if (LoadStringsFromFile(ExpandConstant('{localappdata}\SolaceVI\loaded.txt'), Lines) or
      LoadStringsFromFile(ExpandConstant('{localappdata}\OutfitBodyManager\loaded.txt'), Lines)) and (GetArrayLength(Lines) > 0) then begin
    Line := Lines[0];
    P := Pos('|', Line);
    if P > 0 then Line := Copy(Line, 1, P - 1);
    Cand := ExtractFileDir(Line);
    if DirExists(Cand) then begin
      Result := Cand;
      exit;
    end;
  end;
  Runners[0] := 'victory'; Runners[1] := 'darner'; Runners[2] := 'larp'; Runners[3] := 'VODKA'; Runners[4] := 'vodka-continued';
  for I := 0 to 4 do begin
    Cand := ExpandConstant('{localappdata}\') + Runners[I] + '\mods';
    if FileExists(Cand + '\ViceHook.dll') then begin
      Result := Cand;
      exit;
    end;
  end;
  for I := 0 to 4 do begin
    Cand := ExpandConstant('{localappdata}\') + Runners[I] + '\mods';
    if DirExists(Cand) then begin
      Result := Cand;
      exit;
    end;
  end;
  Cand := ExpandConstant('{localappdata}\vodka-continued');  // 2.0.1: there with no mods folder yet: the next page offers to make it
  if HasRunner(Cand) then Result := Cand;
end;

procedure InitializeWizard();
begin
  PaintBar(35, $2A0612);
  PaintBar(36, $F6C3D3);
  PaintBar(34, $9A4C6E);
  ModsPage := CreateInputDirPage(wpWelcome, 'Your mods folder', 'Where does your runner load mods from?',
    'Pick the mods folder your runner (VIctory, Darner, LARP, VODKA, Vodka Continued...) loads your mods from: the one with ViceHook.dll ' +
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
     (FileExists(AddBackslash(D) + 'install.bat') and (FileExists(AddBackslash(D) + 'SolaceVI.exe') or FileExists(AddBackslash(D) + 'OutfitBodyManager.exe'))) then begin
    MsgBox('That can''t be your mods folder. Pick the mods folder your runner loads your mods from.', mbError, MB_OK);
    Result := False;
    exit;
  end;
  if not LooksLikeMods(D) and HasRunner(D) then begin
    Result := MsgBox(D + #13#10#13#10 + 'That''s your runner''s folder, and it has no mods folder yet. Make one there?', mbConfirmation, MB_YESNO) = IDYES;
    if Result then begin
      Result := ForceDirectories(D + '\mods');
      if Result then ModsPage.Values[0] := D + '\mods'
      else MsgBox('The mods folder couldn''t be made there. Make a folder called mods in it yourself, then pick it.', mbError, MB_OK);
    end;
  end
  else if not LooksLikeMods(D) then
    Result := MsgBox(D + #13#10#13#10 + 'This folder has no ViceHook.dll and no other mods (.asi) in it. The game only loads the ' +
      'menu from the mods folder your runner uses.' + #13#10#13#10 + 'Use this folder anyway?', mbConfirmation, MB_YESNO) = IDYES;
end;

function ModsDir(Param: String): String;
begin
  Result := RemoveBackslashUnlessRoot(Trim(ModsPage.Values[0]));
end;
