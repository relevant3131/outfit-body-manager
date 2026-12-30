@echo off
rem =================================================================================================================
rem  SolaceVI - uninstaller
rem
rem  Takes SolaceVI.asi (and the 1.0 menu, OutfitManager.asi) out of every mods folder it was installed into
rem  and removes the app's shortcuts. ViceHook and your other mods stay installed.
rem  Your outfits and body types are NOT deleted: they stay in each mods folder's SolaceVI\library folder, so
rem  a reinstall finds them again. So does the backup an update from before 2.0.0 left, in the OutfitBodyManager folder.
rem =================================================================================================================
setlocal EnableExtensions DisableDelayedExpansion
rem 1.3.1: run from a PowerShell 7 window, the Windows PowerShell these scripts start would look for its own modules
rem in PowerShell 7's folders (Get-FileHash and Expand-Archive missing): its own folders only.
set "PSModulePath=%ProgramFiles%\WindowsPowerShell\Modules;%SystemRoot%\system32\WindowsPowerShell\v1.0\Modules"
title SolaceVI - uninstall
set "STATE=%LOCALAPPDATA%\SolaceVI"
call :look
echo.
echo %CP%  SolaceVI%CR%
echo %CW%  Uninstall%CR%
echo %CP%  ----------------------------------------%CR%
echo.
echo  This takes SolaceVI out of your game. Your saved outfits and body types are kept.
echo  Close the game first.
echo.
choice /c YN /n /m "  Uninstall now? [Y/N] "
if errorlevel 2 exit /b 0
taskkill /im SolaceVI.exe >nul 2>&1
rem 2.0.0: OutfitBodyManager is the name it had before: what an older version left under it goes too
taskkill /im OutfitBodyManager.exe >nul 2>&1
rem installs.txt: a mods folder per line (1.0 wrote "package|argument|mods folder": the last field)
for %%S in ("%STATE%" "%LOCALAPPDATA%\OutfitBodyManager") do if exist "%%~S\installs.txt" for /f "usebackq tokens=1,2* delims=|" %%A in ("%%~S\installs.txt") do call :remove_from "%%~A" "%%~C"
powershell -NoProfile -NonInteractive -Command "$p=[Environment]::GetFolderPath('Programs'); foreach ($d in @([Environment]::GetFolderPath('Desktop'), $p)) { foreach ($n in 'SolaceVI', 'Outfit and Body Manager', 'Outfit & Body Manager') { Remove-Item -LiteralPath (Join-Path $d ($n + '.lnk')) -ErrorAction SilentlyContinue } }; foreach ($g in 'SolaceVI', 'Outfit & Body Manager') { foreach ($n in $g, ('Update ' + $g), 'Install into the game again') { Remove-Item -LiteralPath (Join-Path (Join-Path $p $g) ($n + '.lnk')) -ErrorAction SilentlyContinue }; $f=Join-Path $p $g; if ((Test-Path -LiteralPath $f) -and -not @(Get-ChildItem -LiteralPath $f -Force).Count) { Remove-Item -LiteralPath $f } }" >nul 2>&1
del /q "%STATE%\installs.txt" "%LOCALAPPDATA%\OutfitBodyManager\installs.txt" >nul 2>&1
rem The Setup.exe that put this folder here only takes out the files it brought itself: not those that came with an update
if exist "%~dp0unins000.exe" del /q "%~dp0SolaceVI.exe" "%~dp0SolaceVI.asi" "%~dp0OutfitBodyManager.exe" "%~dp0OutfitBodyManager.asi" >nul 2>&1
echo.
echo  Done. To remove the tool's folder too, delete it yourself (it's the one this file is in).
pause
endlocal & exit /b 0

:remove_from
set "M=%~1"
if not "%~2"=="" set "M=%~2"
for %%F in ("SolaceVI.asi" "OutfitBodyManager.asi") do if exist "%M%\%%~F" del /q "%M%\%%~F" && echo  Removed from "%M%"
del /q "%M%\SolaceVI-old-*.bak" "%M%\OutfitBodyManager-old-*.bak" >nul 2>&1
if exist "%M%\OutfitManager.asi" del /q "%M%\OutfitManager.asi"
if exist "%M%\..\OutfitBodyManager-backup\*.asi" echo  Files an earlier install moved out are in "%M%\..\OutfitBodyManager-backup": copy back what you want.
exit /b 0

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
