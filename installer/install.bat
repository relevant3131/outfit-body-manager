@echo off
rem =================================================================================================================
rem  Outfit & Body Manager - installer
rem
rem  Double-click it with the game closed. It:
rem   1. finds your emulator's mods folder: the one with ViceHook.dll in it. ViceHook is needed: it's the script hook
rem      that loads the in-game menu into the game. If it isn't installed yet, this says where to get it and stops;
rem   2. copies OutfitBodyManager.asi (the in-game menu) into every such mods folder. The old Kerosene add-on (OutfitManager.asi)
rem      is moved out, and so is Kerosene if it's there (it asks first): Outfit & Body Manager doesn't use Kerosene, and
rem      the two would change your character at the same time. Moved files go to an OutfitBodyManager-backup folder
rem      next to the mods folder;
rem   3. points the desktop app at your game and puts its shortcut in the Start menu (it asks about the Desktop).
rem  No admin rights. Nothing is downloaded. Run it again any time to repair an install.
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
for %%F in ("OutfitBodyManager.asi" "OutfitBodyManager.exe" "find_mods.ps1") do (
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
echo  It doesn't need Kerosene or any other menu.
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
if "%MODE%"=="update" goto fail_clean
if %MISSING% GTR 0 (
  echo  Found your mods folder, but ViceHook isn't in it:
  for /f "usebackq delims=" %%A in ("%NOVH%") do echo    %%A
  echo.
)

:need_vicehook
echo  ViceHook isn't installed, so the menu can't load yet. To install it:
echo    1. Download the newest ViceHook: %VICEHOOK_URL%
echo    2. Unzip it and run its install.bat. When it asks which menu you want, pick "none"
echo       (Outfit ^& Body Manager is your menu^).
echo    3. Run this install.bat again.
echo.
choice /c YN /n /m "  Open the ViceHook download page now? [Y/N] "
if not errorlevel 2 start "" "%VICEHOOK_URL%"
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
echo.
echo   In game:  hold R3 (press the right stick in) and press d-pad Left, or press F3 on the keyboard.
echo             Change either in the menu: Settings ^> Controls.
echo   On PC:    the "Outfit and Body Manager" shortcut: share and import codes.
echo   Updates:  update.bat in this folder updates everything.
echo.
echo   Shared outfits, body types and creations: https://discord.gg/kd5SGZCt8M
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
set "BK=%M%\..\OutfitBodyManager-backup"
if %N%==0 (
  echo.
  echo  ---- Step 2 of 3: the in-game menu ----------------------------------------------------------
  echo.
)
copy /y "%HERE%OutfitBodyManager.asi" "%M%\OutfitBodyManager.asi" >nul 2>&1 || goto ii_cant
rem The old menu (before the first release) was a Kerosene add-on: it does nothing now, so it goes.
if exist "%M%\OutfitManager.asi" (
  if not exist "%BK%" mkdir "%BK%" >nul 2>&1
  move /y "%M%\OutfitManager.asi" "%BK%\OutfitManager.asi" >nul 2>&1 && echo  The old Kerosene add-on ^(OutfitManager.asi^) moved to the backup folder.
)
if exist "%M%\Kerosene.asi" call :kerosene_out
echo  Installed into "%M%"
set /a N+=1
if %N%==1 set "FIRST_MODS=%M%"
powershell -NoProfile -NonInteractive -Command "$f=Join-Path $env:LOCALAPPDATA 'OutfitBodyManager\installs.txt'; $keep=@(); if (Test-Path -LiteralPath $f) { $keep=@([IO.File]::ReadAllLines($f) | Where-Object { $_.Trim() -and ($_.Split('|')[-1] -ne $env:M) }) }; [IO.File]::WriteAllLines($f, [string[]]($keep + $env:M))" >nul 2>&1
exit /b 0
:ii_cant
echo  Couldn't write into "%M%". Is the game still running?
exit /b 0

rem ---- Kerosene in the mods folder: moved out (asked first; on an update only the build 1.0 installed) --------------
:kerosene_out
set "OURS="
findstr /m /l /c:"kerosene.bodyshape.set" "%M%\Kerosene.asi" >nul 2>&1 && set "OURS=1"
if "%MODE%"=="update" if not defined OURS (
  echo  Kerosene.asi is in "%M%". It isn't needed, and it changes your character at the same time as this menu:
  echo  run install.bat ^(not update.bat^) to move it out, or delete it yourself.
  exit /b 0
)
if "%MODE%"=="update" goto ko_move
echo.
echo  Kerosene is in "%M%".
echo  Outfit ^& Body Manager doesn't use it any more, and the two would change your character at the same time.
choice /c YN /n /m "  Move Kerosene.asi to the backup folder? [Y/N] "
if errorlevel 2 (
  echo  Kerosene stays. While it's there the menu leaves your body shape and looks to Kerosene.
  exit /b 0
)
:ko_move
if not exist "%BK%" mkdir "%BK%" >nul 2>&1
move /y "%M%\Kerosene.asi" "%BK%\Kerosene.asi" >nul 2>&1 && echo  Kerosene.asi moved to the backup folder ^(its settings folder, mods\Kerosene, stays^).
exit /b 0

:fail_clean
del /q "%FOUND%" "%NOVH%" >nul 2>&1
:fail
echo.
echo  Nothing more was changed.
if not defined NOPAUSE if not "%MODE%"=="update" pause
endlocal & exit /b 1
