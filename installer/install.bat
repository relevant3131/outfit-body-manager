@echo off
rem =================================================================================================================
rem  Outfit & Body Manager - installer
rem
rem  Double-click it with the game closed. It:
rem   1. runs Kerosene's own installer (the kerosene folder here is Kerosene's official release, unchanged): it finds
rem      your emulator's mods folder, installs or updates Kerosene and ViceHook, backs up whatever it replaces in a
rem      Kerosene-backup folder, and moves out any second copy of Kerosene (an old one under another name, such as
rem      flock.asi), so nothing runs twice;
rem   2. copies this folder's OutfitManager.asi (the in-game menu) and Kerosene.asi (Kerosene with the outfit and body
rem      services the menu uses) into every mods folder Kerosene is installed in;
rem   3. points the desktop app at your game and puts its shortcut on the Desktop and in the Start menu.
rem  No admin rights. Nothing is downloaded. Run it again any time to repair an install.
rem
rem  Options: install.bat /update     - what update.bat runs: the folders installed into before, no questions
rem           install.bat /fromsetup  - what Setup.exe runs: no shortcut and no app start (the wizard asks about both)
rem           install.bat /nopause    - don't wait for a key at the end
rem           anything else goes to Kerosene's installer (install.bat victory, install.bat "D:\Games\larp", ...)
rem =================================================================================================================
setlocal EnableExtensions DisableDelayedExpansion
cd /d "%~dp0"
title Outfit ^& Body Manager - install
set "HERE=%~dp0"
set "STATE=%LOCALAPPDATA%\OutfitBodyManager"
set "MODE="
set "NOPAUSE="
set "FROMSETUP="
set "PASS="
:args
if "%~1"=="" goto args_done
if /i "%~1"=="/update" (set "MODE=update") else if /i "%~1"=="/nopause" (set "NOPAUSE=1") else if /i "%~1"=="/fromsetup" (set "FROMSETUP=1") else set PASS=%PASS% "%~1"
shift
goto args
:args_done

echo.
echo  ==========================================================
echo    Outfit ^& Body Manager - install
echo  ==========================================================
echo.
for %%F in ("OutfitManager.asi" "Kerosene.asi" "OutfitBodyManager.exe" "kerosene\victory-darner\install.bat" "kerosene\larp\install.bat") do (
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
if "%MODE%"=="update" goto update_kerosene

echo  Close the game before you go on.
echo.
echo  Which emulator do you play on?
echo    [1] VIctory, foxhound, Ocean Drive or darner   (most people)
echo    [2] larp, or a larp fork: CNF, Vodka, Nerr, MiniXS, SHADDER, bandaid, larp-more-better
echo.
choice /c 12 /n /m "  Press 1 or 2: "
if errorlevel 2 (set "PKG=larp") else set "PKG=victory-darner"
echo.
echo  ---- Step 1 of 3: Kerosene (its own installer) ---------------------------------------------
echo.
call "kerosene\%PKG%\install.bat" %PASS% /nopause
if errorlevel 1 (
  echo.
  echo  Kerosene's installer stopped, so nothing else was changed. Read what it said above, then run
  echo  install.bat again.
  goto fail
)
goto ours

:update_kerosene
rem update.bat: Kerosene's installer again for each copy installed before (it says what to pass it), no questions.
echo  ---- Kerosene, for every install ---------------------------------------------------------------
echo.
if not exist "%STATE%\installs.txt" (
  echo  No earlier install was found: double-click install.bat instead.
  goto fail
)
for /f "usebackq tokens=1,2* delims=|" %%A in ("%STATE%\installs.txt") do (
  if exist "%%~C\Kerosene.asi" call :kerosene_update "%%~A" "%%~B" "%%~C"
)

goto ours
:kerosene_update
echo  "%~3"
call "kerosene\%~1\install.bat" "%~2" /y /nopause
exit /b 0

:ours
echo.
echo  ---- Step 2 of 3: the in-game menu ----------------------------------------------------------
echo.
rem Every mods folder Kerosene is installed in, as its own installer lists them (/list), turned into
rem "package|what to pass its installer|mods folder" lines by PowerShell (empty fields kept).
set "RAW=%TEMP%\obm-list-%RANDOM%.txt"
set "FOUND=%TEMP%\obm-found-%RANDOM%.txt"
call "kerosene\victory-darner\install.bat" /list > "%RAW%" 2>nul
call "kerosene\larp\install.bat" /list >> "%RAW%" 2>nul
powershell -NoProfile -NonInteractive -Command "$seen=@{}; $out=@(); foreach ($l in [IO.File]::ReadAllLines($env:RAW)) { $p=$l.Split('|'); if ($p.Count -lt 6 -or $p[0] -ne 'KEROSENE-INSTALL') { continue }; $m=$p[4].Trim(); if (-not $m -or $seen.ContainsKey($m.ToLowerInvariant())) { continue }; $seen[$m.ToLowerInvariant()]=1; $pk='victory-darner'; if ($p[2] -eq 'larp') { $pk='larp' }; $arg=$p[3]; if (-not $arg) { $arg=$m }; $out += ($pk+'|'+$arg+'|'+$m) }; [IO.File]::WriteAllLines($env:FOUND, [string[]]$out)" >nul 2>&1
set /a N=0
if exist "%FOUND%" for /f "usebackq tokens=1,2* delims=|" %%A in ("%FOUND%") do call :install_into "%%~A" "%%~B" "%%~C"
del /q "%RAW%" "%FOUND%" >nul 2>&1
if %N% GTR 0 goto app
if "%MODE%"=="update" goto fail

:ask_folder
echo  Couldn't find where Kerosene is installed.
echo  Paste your mods folder (the one with Kerosene.asi in it) and press Enter. Just Enter stops here.
set "ASK="
set /p "ASK=  > "
if not defined ASK goto fail
set "ASK=%ASK:"=%"
call :install_into "victory-darner" "%ASK%" "%ASK%"
if %N%==0 goto ask_folder

:app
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
echo   In game:  F3, or hold RB and press d-pad Down: the quick menu.
echo             Also in Kerosene's menu: Addons ^> Outfit ^& Body Manager.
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

rem ---- %1 Kerosene's package for the folder   %2 what to pass its installer   %3 the mods folder ------------------
:install_into
set "PK=%~1"
set "ARG=%~2"
set "M=%~3"
if exist "%M%\Kerosene.asi" goto ii_have
echo  "%M%": no Kerosene.asi there, skipped.
exit /b 0
:ii_have
rem Kerosene's own build is kept once, so uninstall.bat can put it back.
if not exist "%M%\..\Kerosene-backup" mkdir "%M%\..\Kerosene-backup" >nul 2>&1
findstr /m /l /c:"kerosene.bodyshape.set" "%M%\Kerosene.asi" >nul 2>&1 || copy /y "%M%\Kerosene.asi" "%M%\..\Kerosene-backup\Kerosene-official.asi" >nul
copy /y "%HERE%Kerosene.asi" "%M%\Kerosene.asi" >nul 2>&1 || goto ii_cant
copy /y "%HERE%OutfitManager.asi" "%M%\OutfitManager.asi" >nul 2>&1 || goto ii_cant
echo  Installed into "%M%"
set /a N+=1
if %N%==1 set "FIRST_MODS=%M%"
powershell -NoProfile -NonInteractive -Command "$f=Join-Path $env:LOCALAPPDATA 'OutfitBodyManager\installs.txt'; $new=$env:PK+'|'+$env:ARG+'|'+$env:M; $keep=@(); if (Test-Path -LiteralPath $f) { $keep=@([IO.File]::ReadAllLines($f) | Where-Object { $_.Trim() -and ($_.Split('|')[-1] -ne $env:M) }) }; [IO.File]::WriteAllLines($f, [string[]]($keep + $new))" >nul 2>&1
exit /b 0
:ii_cant
echo  Couldn't write into "%M%". Is the game still running?
exit /b 0

:fail
echo.
echo  Nothing more was changed.
if not defined NOPAUSE if not "%MODE%"=="update" pause
endlocal & exit /b 1
