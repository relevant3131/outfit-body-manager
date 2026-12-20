@echo off
rem =================================================================================================================
rem  Outfit & Body Manager - installer
rem
rem  Double-click it with the game closed. It:
rem   1. finds your emulator's mods folder: the one with ViceHook.dll in it. ViceHook is needed: it's the script hook
rem      that loads the in-game menu into the game. If it isn't installed yet, it offers to download and install it
rem      (get_vicehook.ps1: ViceHook's newest official release, checked against its SHA-256, installed by ViceHook's
rem      own installer with no menu of its own);
rem   2. copies OutfitBodyManager.asi (the in-game menu) into every such mods folder. Other mods stay where they are and
rem      keep working: the menu runs beside them. Only this tool's own old file (OutfitManager.asi) is taken out;
rem   3. points the desktop app at your game and puts its shortcut in the Start menu (it asks about the Desktop).
rem  No admin rights. Nothing is downloaded unless you say yes to ViceHook. Run it again any time to repair an install.
rem
rem  Options: install.bat /update     - what update.bat runs: the folders installed into before, no questions
rem           install.bat /fromsetup  - what Setup.exe runs: no shortcut and no app start (the wizard asks about both)
rem           install.bat /nopause    - don't wait for a key at the end
rem           install.bat "D:\Games\vodka\target\release"  - also look there (the emulator's folder or its mods folder)
rem =================================================================================================================
setlocal EnableExtensions DisableDelayedExpansion
cd /d "%~dp0"
title Outfit ^& Body Manager - install
set "HERE=%~dp0"
set "STATE=%LOCALAPPDATA%\OutfitBodyManager"
set "VICEHOOK_URL=https://github.com/0x000NULL/vicehook/releases/latest"
set "MODE="
set "NOPAUSE="
set "FROMSETUP="
set "EXTRA="
set "BLOCKED="
:args
if "%~1"=="" goto args_done
if /i "%~1"=="/update" (set "MODE=update") else if /i "%~1"=="/nopause" (set "NOPAUSE=1") else if /i "%~1"=="/fromsetup" (set "FROMSETUP=1") else set "EXTRA=%~1"
shift
goto args
:args_done

echo.
echo  ==========================================================
echo    Outfit ^& Body Manager - install
echo  ==========================================================
echo.
for %%F in ("OutfitBodyManager.asi" "OutfitBodyManager.exe" "find_mods.ps1" "get_vicehook.ps1") do (
  if not exist "%%~F" (
    echo  %%~F is missing from this folder. Extract the whole zip again, then run install.bat.
    goto fail
  )
)
tasklist /fi "imagename eq OutfitBodyManager.exe" 2>nul | find /i "OutfitBodyManager.exe" >nul && (
  echo  Closing the Outfit ^& Body Manager app so its files can be replaced...
  taskkill /im OutfitBodyManager.exe >nul 2>&1
  timeout /t 2 /nobreak >nul
)
if not exist "%STATE%" mkdir "%STATE%"
if "%MODE%"=="update" goto find
echo  Close the game before you go on.
echo.
echo  Outfit ^& Body Manager needs ViceHook, the script hook that loads the in-game menu into the game.
echo  Your other mods can stay: it runs beside them.
echo.

:find
echo  ---- Step 1 of 3: your mods folder ---------------------------------------------------------
echo.
set "FOUND=%TEMP%\obm-found-%RANDOM%.txt"
set "NOVH=%TEMP%\obm-novh-%RANDOM%.txt"
powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%HERE%find_mods.ps1" -Extra "%EXTRA%" > "%FOUND%" 2>nul
set /a N=0
set /a MISSING=0
type nul > "%NOVH%"
for /f "usebackq tokens=1,2 delims=|" %%A in ("%FOUND%") do (
  if "%%~B"=="1" (call :install_into "%%~A") else (echo %%~A>> "%NOVH%")
)
for /f "usebackq delims=" %%A in ("%NOVH%") do set /a MISSING+=1
if %N% GTR 0 goto app
if defined BLOCKED goto fail_clean
if "%MODE%"=="update" goto fail_clean
if %MISSING% GTR 0 (
  echo  Found your mods folder, but ViceHook isn't in it:
  for /f "usebackq delims=" %%A in ("%NOVH%") do echo    %%A
  echo.
)

:need_vicehook
if defined VH_TRIED goto vh_manual
echo  ViceHook isn't installed, so the menu can't load yet. I can download the newest official ViceHook from its
echo  GitHub page, check it, and install it for you (with no menu of its own: Outfit ^& Body Manager is your menu^).
echo.
choice /c YN /n /m "  Download and install ViceHook now? [Y/N] "
set "VH_TRIED=1"
if errorlevel 2 goto vh_manual
echo.
set "VH_INTO="
for /f "usebackq delims=" %%A in ("%NOVH%") do if not defined VH_INTO set "VH_INTO=%%A"
powershell -NoProfile -ExecutionPolicy Bypass -File "%HERE%get_vicehook.ps1" -ModsFolder "%VH_INTO%"
if errorlevel 1 goto vh_manual
echo.
powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%HERE%find_mods.ps1" -Extra "%EXTRA%" > "%FOUND%" 2>nul
for /f "usebackq tokens=1,2 delims=|" %%A in ("%FOUND%") do if "%%~B"=="1" call :install_into "%%~A"
if %N% GTR 0 goto app
echo  ViceHook was installed, but no mods folder with it was found where this looks.

:vh_manual
echo.
echo  To install ViceHook yourself: download it from %VICEHOOK_URL%, unzip it,
echo  run its install.bat and pick "none" when it asks which menu you want. Then run this install.bat again.
echo.
echo  ViceHook is already installed somewhere else? Paste that mods folder (or the folder your emulator runs from)
echo  and press Enter. Just Enter stops here.
set "ASK="
set /p "ASK=  > "
if not defined ASK goto fail_clean
set "ASK=%ASK:"=%"
powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%HERE%find_mods.ps1" -Extra "%ASK%" > "%FOUND%" 2>nul
for /f "usebackq tokens=1,2 delims=|" %%A in ("%FOUND%") do if "%%~B"=="1" call :install_into "%%~A"
if %N% GTR 0 goto app
echo.
echo  No ViceHook.dll there either.
goto need_vicehook

:app
del /q "%FOUND%" "%NOVH%" >nul 2>&1
echo.
echo  ---- Step 3 of 3: the desktop app -----------------------------------------------------------
echo.
powershell -NoProfile -NonInteractive -Command "$f=Join-Path $env:APPDATA 'OutfitBodyManager\config.json'; $c=[ordered]@{}; try { $o=Get-Content -Raw -LiteralPath $f | ConvertFrom-Json; $o.psobject.Properties | ForEach-Object { $c[$_.Name]=$_.Value } } catch {}; $c['game_folder']=$env:FIRST_MODS; New-Item -ItemType Directory -Force -Path (Split-Path $f) | Out-Null; [IO.File]::WriteAllText($f, ($c | ConvertTo-Json))" >nul 2>&1
if defined FROMSETUP goto app_done
if "%MODE%"=="update" goto app_done
echo.
choice /c YN /n /m "  Put an Outfit & Body Manager shortcut on your Desktop? [Y/N] "
if errorlevel 2 (set "DESK=") else set "DESK=1"
powershell -NoProfile -NonInteractive -Command "$s=New-Object -ComObject WScript.Shell; $where=@([Environment]::GetFolderPath('Programs')); if ($env:DESK) { $where += [Environment]::GetFolderPath('Desktop') }; foreach ($d in $where) { $l=$s.CreateShortcut((Join-Path $d 'Outfit and Body Manager.lnk')); $l.TargetPath=(Join-Path $env:HERE 'OutfitBodyManager.exe'); $l.WorkingDirectory=$env:HERE; $l.Description='Save, wear and share outfits and body types'; $l.Save() }" >nul 2>&1
if defined DESK (echo  "Outfit and Body Manager" is on your Desktop and in the Start menu.) else echo  "Outfit and Body Manager" is in your Start menu.
:app_done
echo.
echo  ==========================================================
echo    Done: installed into %N% mods folder(s).
echo  ==========================================================
if defined BLOCKED echo    !! One mods folder still has the old menu (see above^): close the game and run install.bat again.
echo.
echo   In game:  hold R3 (press the right stick in) and press d-pad Left, or press F3 on the keyboard.
echo             Change either in the menu: Settings ^> Controls.
echo   On PC:    the "Outfit and Body Manager" shortcut: share and import codes.
echo   Updates:  update.bat in this folder updates everything.
echo.
echo   Outfits and body types other players made, ready to import: https://discord.gg/kd5SGZCt8M
echo.
if defined FROMSETUP goto done_wait
if "%MODE%"=="update" goto done_wait
choice /c YN /n /m "  Open Outfit & Body Manager now? [Y/N] "
if not errorlevel 2 start "" "%HERE%OutfitBodyManager.exe"
endlocal & exit /b 0
:done_wait
if not defined NOPAUSE if not "%MODE%"=="update" pause
endlocal & exit /b 0

rem ---- %1 a mods folder with ViceHook.dll in it -------------------------------------------------------------------
:install_into
set "M=%~1"
if %N%==0 (
  echo.
  echo  ---- Step 2 of 3: the in-game menu ----------------------------------------------------------
  echo.
)
del /q "%M%\OutfitBodyManager-old-*.bak" >nul 2>&1
copy /y "%HERE%OutfitBodyManager.asi" "%M%\OutfitBodyManager.asi" >nul 2>&1 || call :ii_aside
rem 1.1.1: checked, so an install never says it worked while the game still has the old menu.
fc /b "%HERE%OutfitBodyManager.asi" "%M%\OutfitBodyManager.asi" >nul 2>&1 || goto ii_cant
rem This tool's own old menu file (before the first release): replaced by OutfitBodyManager.asi.
if exist "%M%\OutfitManager.asi" del /q "%M%\OutfitManager.asi" >nul 2>&1 && echo  The old Outfit ^& Body Manager menu file ^(OutfitManager.asi^) was replaced.
rem 1.0.0's installer moved other mods it found into OutfitBodyManager-backup beside the mods folder. They go back,
rem since this menu runs beside them (one already back in the mods folder is left as it is).
if exist "%M%\..\OutfitBodyManager-backup\*.asi" for %%B in ("%M%\..\OutfitBodyManager-backup\*.asi") do (
  if /i not "%%~nxB"=="OutfitManager.asi" if not exist "%M%\%%~nxB" move /y "%%~fB" "%M%\%%~nxB" >nul 2>&1 && echo  %%~nxB, moved out by an earlier install, is back in the mods folder.
)
echo  Installed into "%M%"
set /a N+=1
if %N%==1 set "FIRST_MODS=%M%"
powershell -NoProfile -NonInteractive -Command "$f=Join-Path $env:LOCALAPPDATA 'OutfitBodyManager\installs.txt'; $keep=@(); if (Test-Path -LiteralPath $f) { $keep=@([IO.File]::ReadAllLines($f) | Where-Object { $_.Trim() -and ($_.Split('|')[-1] -ne $env:M) }) }; [IO.File]::WriteAllLines($f, [string[]]($keep + $env:M))" >nul 2>&1
exit /b 0
:ii_aside
rem The game still has the old menu open: it can't be overwritten, but it can be renamed. It's moved aside (never
rem loaded, deleted by the next install) and the new one goes in, for the next start of the game.
ren "%M%\OutfitBodyManager.asi" "OutfitBodyManager-old-%RANDOM%%RANDOM%.bak" >nul 2>&1
copy /y "%HERE%OutfitBodyManager.asi" "%M%\OutfitBodyManager.asi" >nul 2>&1 && echo  The game is running: the new menu is in, and it loads the next time you start the game.
exit /b 0
:ii_cant
echo.
echo  !! Couldn't put the new in-game menu into "%M%".
echo  !! The game there still has the old one. Close the game, then run install.bat again.
echo.
set "BLOCKED=1"
exit /b 0

:fail_clean
del /q "%FOUND%" "%NOVH%" >nul 2>&1
:fail
echo.
echo  Nothing more was changed.
if not defined NOPAUSE if not "%MODE%"=="update" pause
endlocal & exit /b 1
