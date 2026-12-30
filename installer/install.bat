@echo off
rem =================================================================================================================
rem  SolaceVI - installer
rem
rem  Double-click it with the game closed. It:
rem   1. asks which mods folder to install into, before anything is installed (choose_mods.ps1): the one the player's
rem      runner loads mods from, with ViceHook.dll and their other .asi mods in it. The folders found on this PC are
rem      offered; the pick is checked. 1.1.3: earlier versions installed into the folders they guessed before asking,
rem      and the game never loaded the menu when the runner used another folder;
rem   2. ViceHook is needed: it's the script hook that loads the in-game menu. If it isn't in that folder, it offers to
rem      download it (get_vicehook.ps1: ViceHook's newest official release, checked against its SHA-256) and puts
rem      ViceHook.dll into that folder only;
rem   3. copies SolaceVI.asi (the in-game menu) into that folder, with its own folder (SolaceVI\library).
rem      Other mods stay where they are and keep working. A menu an earlier version put in another folder is offered
rem      for removal, and the saves there are copied over (tidy_installs.ps1);
rem   4. points the desktop app at that folder and puts its shortcut in the Start menu (it asks about the Desktop).
rem  No admin rights. Nothing is downloaded unless you say yes to ViceHook. Run it again any time to repair an install.
rem
rem  Options: install.bat /update     - what update.bat runs: the folder the game loaded the menu from (asked when unknown)
rem           install.bat /fromsetup  - what Setup.exe runs: no shortcut and no app start (the wizard asks about both)
rem           install.bat /mods "D:\..\mods"  - the mods folder (Setup.exe's first page): checked, then used
rem           install.bat /nopause    - don't wait for a key at the end
rem           install.bat "D:\Games\<runner>"  - the same as /mods (the runner's folder or its mods folder)
rem =================================================================================================================
setlocal EnableExtensions DisableDelayedExpansion
rem 1.3.1: run from a PowerShell 7 window, the Windows PowerShell these scripts start would look for its own modules
rem in PowerShell 7's folders (Get-FileHash and Expand-Archive missing): its own folders only.
set "PSModulePath=%ProgramFiles%\WindowsPowerShell\Modules;%SystemRoot%\system32\WindowsPowerShell\v1.0\Modules"
cd /d "%~dp0"
title SolaceVI - install
set "HERE=%~dp0"
call :look
set "STATE=%LOCALAPPDATA%\SolaceVI"
set "VICEHOOK_URL=https://github.com/0x000NULL/vicehook/releases/latest"
rem 1.3.3: the oldest ViceHook the menu's newest features need (Body Part Sizes: ViceHook's bone transforms, 0.28.1)
set "VH_NEED=0.28.1"
set "MODE="
set "NOPAUSE="
set "FROMSETUP="
set "GIVEN="
set "BLOCKED="
:args
if "%~1"=="" goto args_done
if /i "%~1"=="/mods" (
  set "GIVEN=%~2"
  shift
  shift
  goto args
)
if /i "%~1"=="/update" (set "MODE=update") else if /i "%~1"=="/nopause" (set "NOPAUSE=1") else if /i "%~1"=="/fromsetup" (set "FROMSETUP=1") else set "GIVEN=%~1"
shift
goto args
:args_done

echo.
echo %CP% SolaceVI%CR%
echo %CW% Install%CR%
echo %CP% ----------------------------------------%CR%
echo.
for %%F in ("SolaceVI.asi" "SolaceVI.exe" "choose_mods.ps1" "tidy_installs.ps1" "carry_over.ps1" "get_vicehook.ps1") do (
  if not exist "%%~F" (
    echo  %%~F is missing from this folder. Extract the whole zip again, then run install.bat.
    goto fail
  )
)
rem 2.0.0: OutfitBodyManager is the name the tool had before: its app, menu, folders and shortcuts are looked for under both
for %%E in ("SolaceVI.exe" "OutfitBodyManager.exe") do tasklist /fi "imagename eq %%~E" 2>nul | find /i "%%~E" >nul && (
  echo  Closing the app so its files can be replaced...
  taskkill /im "%%~E" >nul 2>&1
  timeout /t 2 /nobreak >nul
)
powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%HERE%carry_over.ps1" <nul
if not exist "%STATE%" mkdir "%STATE%"
if "%MODE%"=="update" goto find
echo  Close the game before you go on.
echo.
echo  SolaceVI needs ViceHook, the script hook that loads the in-game menu into the game.
echo  Your other mods can stay: it runs beside them.
echo.

:find
set /a N=0
if not defined GIVEN goto given_ok
if "%GIVEN:~-1%"=="\" set "GIVEN=%GIVEN:~0,-1%"
:given_ok
rem 1.1.3: the mods folder first, picked and checked, before anything is installed or downloaded.
set "PICKED=%TEMP%\solacevi-pick-%RANDOM%%RANDOM%.txt"
del /q "%PICKED%" "%PICKED%.vise" "%PICKED%.second" >nul 2>&1
set "UPD="
if "%MODE%"=="update" set "UPD=-Update"
powershell -NoProfile -STA -ExecutionPolicy Bypass -File "%HERE%choose_mods.ps1" -Out "%PICKED%" -Given "%GIVEN%" %UPD%
set "M="
if exist "%PICKED%" set /p M=<"%PICKED%"
if exist "%PICKED%" del /q "%PICKED%" >nul 2>&1
set "VISE="
if exist "%PICKED%.vise" set /p VISE=<"%PICKED%.vise"
if exist "%PICKED%.vise" del /q "%PICKED%.vise" >nul 2>&1
if not defined M (
  echo.
  echo  No mods folder was picked, so nothing was installed. Run install.bat again when you know which folder your
  echo  runner loads mods from.
  goto fail
)
set "HADMENU=0"
if exist "%M%\SolaceVI.asi" set "HADMENU=1"
if exist "%M%\OutfitBodyManager.asi" set "HADMENU=1"
rem 1.3.5: VISE beside the runner brings its own ViceHook.dll, and two hooks in one runner crash the game: none of ours goes in
rem 1.4.4: choose_mods.ps1 finds it beside the runner's program too, for a mods folder that's somewhere else (Vodka's in AppData)
if defined VISE goto vise_note
if exist "%M%\ViceHook.dll" goto vh_check

:need_vicehook
echo.
echo %CP% ViceHook%CR%
echo.
echo  ViceHook isn't in that folder. It's the script hook that loads the in-game menu, so the menu can't load
echo  without it. I can put the official ViceHook that comes with this download (or the newest one from its GitHub
echo  page, checked^) into "%M%" (with no menu of its own: SolaceVI is your menu^).
echo  If you use VISE, press N: it brings its own ViceHook, and two in one game crash it.
echo.
choice /c YN /n /m "  Install ViceHook now? [Y/N] "
if errorlevel 2 goto vh_manual
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%HERE%get_vicehook.ps1" -ModsFolder "%M%"
if errorlevel 1 goto vh_manual
goto put_menu

:vh_check
rem 1.3.3: a ViceHook that's there but older than the menu needs is offered an update (Nate: the installer brings ViceHook)
powershell -NoProfile -ExecutionPolicy Bypass -File "%HERE%get_vicehook.ps1" -ModsFolder "%M%" -CheckOnly -Need %VH_NEED%
if not errorlevel 2 goto put_menu
echo.
echo  Some of the menu's newest features (Body Part Sizes) need ViceHook %VH_NEED% or newer. I can put the official
echo  ViceHook that comes with this download in place of the old ViceHook.dll in "%M%". Your mods stay as they are.
echo.
choice /c YN /n /m "  Update ViceHook now? [Y/N] "
if errorlevel 2 goto put_menu
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%HERE%get_vicehook.ps1" -ModsFolder "%M%"
if errorlevel 1 (
  echo  ViceHook wasn't updated. The menu works without it; only Body Part Sizes waits for a newer ViceHook.
  echo  To update it yourself: download it from %VICEHOOK_URL% and put ViceHook.dll into "%M%".
)
goto put_menu

:vise_note
echo.
echo  VISE is installed for this runner, in "%VISE%".
echo  It brings its own ViceHook, so I don't put in a second one (two in one runner can crash the game^).
rem 1.4.4: another ViceHook.dll the runner would load too: set aside (renamed, never deleted) when the player says so
if exist "%PICKED%.second" goto vise_second
echo  The menu runs on VISE's. Body Part Sizes needs VISE 1.0.0 or newer there.
goto put_menu
:vise_second
for /f "usebackq delims=" %%S in ("%PICKED%.second") do call :second_hook "%%S"
del /q "%PICKED%.second" >nul 2>&1
goto put_menu

:vh_manual
echo.
echo  To install ViceHook yourself: download it from %VICEHOOK_URL%, unzip it, and put ViceHook.dll into
echo  "%M%". The menu goes in now and loads once ViceHook.dll is there.
echo.

:put_menu
echo.
echo %CP% Step 2 of 3: the in-game menu%CR%
echo.
call :install_into "%M%"
if %N%==0 goto fail
powershell -NoProfile -ExecutionPolicy Bypass -File "%HERE%tidy_installs.ps1" -Keep "%M%" -HadMenu %HADMENU%
goto app

:app
echo.
echo %CP% Step 3 of 3: the desktop app%CR%
echo.
powershell -NoProfile -NonInteractive -Command "$f=Join-Path $env:APPDATA 'SolaceVI\config.json'; $c=[ordered]@{}; try { $o=Get-Content -Raw -LiteralPath $f | ConvertFrom-Json; $o.psobject.Properties | ForEach-Object { $c[$_.Name]=$_.Value } } catch {}; $c['game_folder']=$env:FIRST_MODS; New-Item -ItemType Directory -Force -Path (Split-Path $f) | Out-Null; [IO.File]::WriteAllText($f, ($c | ConvertTo-Json))" >nul 2>&1
powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%HERE%carry_over.ps1" -Tool "%HERE%." <nul
if defined FROMSETUP goto app_done
if "%MODE%"=="update" goto app_done
echo.
choice /c YN /n /m "  Put a SolaceVI shortcut on your Desktop? [Y/N] "
if errorlevel 2 (set "DESK=") else set "DESK=1"
powershell -NoProfile -NonInteractive -Command "$s=New-Object -ComObject WScript.Shell; $where=@([Environment]::GetFolderPath('Programs')); if ($env:DESK) { $where += [Environment]::GetFolderPath('Desktop') }; foreach ($d in $where) { $l=$s.CreateShortcut((Join-Path $d 'SolaceVI.lnk')); $l.TargetPath=(Join-Path $env:HERE 'SolaceVI.exe'); $l.WorkingDirectory=$env:HERE; $l.Description='Save, wear and share outfits and body types'; $l.Save() }" >nul 2>&1
if defined DESK (echo  "SolaceVI" is on your Desktop and in the Start menu.) else echo  "SolaceVI" is in your Start menu.
:app_done
echo.
echo %CP% ----------------------------------------%CR%
echo %CW% Done: installed into "%FIRST_MODS%"%CR%
echo %CP% ----------------------------------------%CR%
if defined BLOCKED echo    !! One mods folder still has the old menu (see above^): close the game and run install.bat again.
echo.
echo   In game:  hold R3 (press the right stick in) and press d-pad Left, or press F3 on the keyboard.
echo             Change either in the menu: Settings ^> Open (Controller) or Open (Keyboard).
echo   On PC:    the "SolaceVI" shortcut: share and import codes.
echo   Updates:  update.bat in this folder updates everything.
echo.
echo   Outfits and body types other players made, ready to import: https://discord.gg/kd5SGZCt8M
echo.
if defined FROMSETUP goto done_wait
if "%MODE%"=="update" goto done_wait
choice /c YN /n /m "  Open SolaceVI now? [Y/N] "
if not errorlevel 2 start "" "%HERE%SolaceVI.exe"
endlocal & exit /b 0
:done_wait
if not defined NOPAUSE if not "%MODE%"=="update" pause
endlocal & exit /b 0

rem ---- %1 a folder with a ViceHook.dll besides VISE's (1.4.4) ------------------------------------------------------
:second_hook
set "S=%~1"
echo.
rem 2.0.0 beta 18: Hanna's PC ran fine with both, and Y here took the real ViceHook away from the menu. So: only when the game crashes
echo  You also have the real ViceHook, in "%S%".
echo  Both can work fine together, and then it's best to keep both. On some PCs the game crashes as it starts.
echo.
echo   N: my game starts fine, or I don't know. Nothing changes.
echo   Y: my game crashes as it starts. I turn the real ViceHook off by renaming it. The menu then runs on VISE's own
echo      ViceHook. Body Part Sizes needs VISE 1.0.0 or newer there.
echo.
choice /c YN /n /m "  Does your game crash as it starts? [Y/N] "
if errorlevel 2 (
  echo  Both stay. If the game ever crashes as it starts, run install.bat again and press Y here.
  exit /b 0
)
set "OFF=ViceHook.dll.off"
if exist "%S%\%OFF%" set "OFF=ViceHook-%RANDOM%%RANDOM%.dll.off"
ren "%S%\ViceHook.dll" "%OFF%" >nul 2>&1
if exist "%S%\ViceHook.dll" (
  echo  !! Couldn't rename it. Close the game, then run install.bat again.
  exit /b 0
)
echo  Turned off: it's %OFF% now. To turn it on again, close the game and rename it back to ViceHook.dll.
exit /b 0

rem ---- %1 a mods folder with ViceHook.dll in it -------------------------------------------------------------------
:install_into
set "M=%~1"
del /q "%M%\SolaceVI-old-*.bak" "%M%\OutfitBodyManager-old-*.bak" >nul 2>&1
copy /y "%HERE%SolaceVI.asi" "%M%\SolaceVI.asi" >nul 2>&1 || call :ii_aside
rem 1.1.1: checked, so an install never says it worked while the game still has the old menu.
fc /b "%HERE%SolaceVI.asi" "%M%\SolaceVI.asi" >nul 2>&1 || goto ii_cant
rem This tool's own old menu file (before the first release): replaced by SolaceVI.asi.
if exist "%M%\OutfitManager.asi" del /q "%M%\OutfitManager.asi" >nul 2>&1 && echo  A very old menu file of this tool's ^(OutfitManager.asi^) was replaced.
rem 1.0.0's installer moved other mods it found into OutfitBodyManager-backup beside the mods folder. They go back,
rem since this menu runs beside them (one already back in the mods folder is left as it is).
if exist "%M%\..\OutfitBodyManager-backup\*.asi" for %%B in ("%M%\..\OutfitBodyManager-backup\*.asi") do (
  if /i not "%%~nxB"=="OutfitManager.asi" if not exist "%M%\%%~nxB" move /y "%%~fB" "%M%\%%~nxB" >nul 2>&1 && echo  %%~nxB, moved out by an earlier install, is back in the mods folder.
)
rem 1.1.3: the menu's own folder, there from the start (the menu fills it the first time the game loads it).
for %%D in ("outfits" "bodies" "both" "poses" "scenes" "themes") do if not exist "%M%\SolaceVI\library\%%~D" mkdir "%M%\SolaceVI\library\%%~D" >nul 2>&1
rem 2.0.0: the saves and settings from the menu's folder under its old name, and the menu file with that name out of the game's way
powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%HERE%carry_over.ps1" -Mods "%M%" <nul
echo  Installed into "%M%"
set /a N+=1
if %N%==1 set "FIRST_MODS=%M%"
powershell -NoProfile -NonInteractive -Command "$f=Join-Path $env:LOCALAPPDATA 'SolaceVI\installs.txt'; $keep=@(); if (Test-Path -LiteralPath $f) { $keep=@([IO.File]::ReadAllLines($f) | Where-Object { $_.Trim() -and ($_.Split('|')[-1] -ne $env:M) }) }; [IO.File]::WriteAllLines($f, [string[]]($keep + $env:M))" >nul 2>&1
exit /b 0
:ii_aside
rem The game still has the old menu open: it can't be overwritten, but it can be renamed. It's moved aside (never
rem loaded, deleted by the next install) and the new one goes in, for the next start of the game.
ren "%M%\SolaceVI.asi" "SolaceVI-old-%RANDOM%%RANDOM%.bak" >nul 2>&1
copy /y "%HERE%SolaceVI.asi" "%M%\SolaceVI.asi" >nul 2>&1 && echo  The game is running: the new menu is in, and it loads the next time you start the game.
exit /b 0
:ii_cant
echo.
echo  !! Couldn't put the new in-game menu into "%M%".
echo  !! The game there still has the old one. Close the game, then run install.bat again.
echo.
set "BLOCKED=1"
exit /b 0

:fail_clean
:fail
echo.
echo  Nothing more was changed.
if not defined NOPAUSE if not "%MODE%"=="update" pause
endlocal & exit /b 1

rem ---- the look (2.0.0): purple and white words, only where a console shows them; plain text everywhere else. The window's own colors, font
rem      and settings are never changed: each line puts its color back.
:look
if defined SV_LOOK exit /b 0
set "SV_LOOK=1" & set "CP=" & set "CW=" & set "CR=" & set "ESC=" & set "WB=0"
if defined NO_COLOR exit /b 0
for /f "tokens=4,6 delims=[]. " %%V in ('ver') do if "%%V"=="10" set "WB=%%W"
if %WB% LSS 15063 exit /b 0
reg query HKCU\Console /v ForceV2 2>nul | find "0x0" >nul && exit /b 0
powershell -NoProfile -NonInteractive -Command "exit [int][Console]::IsOutputRedirected" <nul
if errorlevel 1 exit /b 0
for /f %%E in ('echo prompt $E ^| cmd') do set "ESC=%%E"
if not defined ESC exit /b 0
set "CP=%ESC%[38;2;192;132;252m" & set "CW=%ESC%[97m" & set "CR=%ESC%[0m"
exit /b 0
