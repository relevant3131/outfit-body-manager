@echo off
rem =================================================================================================================
rem  SolaceVI - updater
rem
rem  Double-click it (the game closed). It updates EVERYTHING:
rem   1. asks GitHub for the newest release of the tool (update.cfg says where). If its version is not the one this folder
rem      has (higher or lower: the releases were renumbered once, so a lower number can be the newer build), it
rem      downloads it and checks it against the release's SHA-256 list before using it (nothing is installed that
rem      doesn't match);
rem   2. replaces this folder's files with the new ones (the app, SolaceVI.asi, the scripts). Your outfits and
rem      body types aren't here (they're in the game's mods folder), so they stay;
rem   3. runs install.bat /update: the new SolaceVI.asi into every mods folder installed into before (ViceHook
rem      itself is offered an update when it is older than the menu needs: install.bat, 1.3.3).
rem  2.0.0: a beta ("2.0.0 beta 1" in version.txt) gets the release it leads up to and anything after it, never an older one.
rem  Nor does a version since then go back to one from before it: those have the menu under another file name.
rem  Already up to date? It still does step 3, so every install matches this folder (a repair).
rem  Downloads go to %TEMP% through curl.exe (part of Windows 10 1803 and newer). No admin rights.
rem =================================================================================================================
setlocal EnableExtensions DisableDelayedExpansion
rem 1.3.1: run from a PowerShell 7 window, the Windows PowerShell these scripts start would look for its own modules
rem in PowerShell 7's folders (Get-FileHash and Expand-Archive missing): its own folders only.
set "PSModulePath=%ProgramFiles%\WindowsPowerShell\Modules;%SystemRoot%\system32\WindowsPowerShell\v1.0\Modules"
rem It replaces itself, so it runs from a copy in %TEMP%: a batch file changed while it runs goes wrong.
if /i not "%~1"=="/from" (
  copy /y "%~f0" "%TEMP%\solacevi-update.bat" >nul || (echo Couldn't copy the updater to "%TEMP%". & pause & exit /b 1)
  call "%TEMP%\solacevi-update.bat" /from "%~dp0"
  exit /b
)
set "DEST=%~2"
title SolaceVI - update
call :look
echo.
echo %CP%  SolaceVI%CR%
echo %CW%  Update%CR%
echo %CP%  ----------------------------------------%CR%
echo.
if exist "%DEST%update.cfg" goto have_cfg
echo  update.cfg is missing from "%DEST%". Extract the whole zip again.
goto fail
:have_cfg
for /f "usebackq tokens=1,* delims==" %%A in ("%DEST%update.cfg") do if /i "%%A"=="REPO" set "REPO=%%B"
set "HAVE=0.0.0"
if exist "%DEST%version.txt" set /p HAVE=<"%DEST%version.txt"
set "CURL="
for %%C in (curl.exe) do set "CURL=%%~$PATH:C"
if not defined CURL if exist "%SystemRoot%\System32\curl.exe" set "CURL=%SystemRoot%\System32\curl.exe"
if not defined CURL (echo  curl.exe isn't on this PC ^(Windows 10 1803 and newer have it^). & goto fail)
set "WORK=%TEMP%\solacevi-update"
if exist "%WORK%" rmdir /s /q "%WORK%"
mkdir "%WORK%"

echo  You have version %HAVE%. Asking GitHub for the newest...
"%CURL%" -fsSL --retry 2 -H "Accept: application/vnd.github+json" -H "User-Agent: SolaceVI-updater" -o "%WORK%\release.json" "https://api.github.com/repos/%REPO%/releases/latest"
if errorlevel 1 (
  echo  Couldn't reach GitHub: no internet, or GitHub is down. Nothing was changed. Try again later.
  goto fail
)
set "AHEAD=" & set "REL_VER=" & set "ZIP_URL=" & set "ZIP_NAME=" & set "SUMS_URL=" & set "NEWER="
for /f "usebackq tokens=1,* delims==" %%A in (`powershell -NoProfile -NonInteractive -Command "$r=Get-Content -Raw -LiteralPath (Join-Path $env:WORK 'release.json') | ConvertFrom-Json; $v=([string]$r.tag_name) -replace '^v',''; 'REL_VER='+$v; foreach ($a in @($r.assets)) { if ($a.name -like 'SolaceVI-*-portable.zip') { 'ZIP_URL='+$a.browser_download_url; 'ZIP_NAME='+$a.name }; if ($a.name -like 'SolaceVI-*-SHA256SUMS.txt') { 'SUMS_URL='+$a.browser_download_url } }; $h=([string]$env:HAVE).Trim(); try { $r1=[version](($v -split '[- ]')[0]); $h1=[version](($h -split '[- ]')[0]); if ($h -like '*beta*') { if ($r1 -ge $h1) { 'NEWER=1' } else { 'AHEAD=1' } } elseif ($r1 -lt $h1 -and -not @($r.assets | Where-Object { $_.name -like 'SolaceVI-*-portable.zip' }).Count) { 'AHEAD=1' } elseif ($r1 -ne $h1) { 'NEWER=1' } } catch { 'NEWER=1' }"`) do set "%%A=%%B"
if not defined REL_VER (echo  GitHub's answer had no release in it. Nothing was changed. & goto fail)
if defined AHEAD (
  echo  You have %HAVE%, ahead of the newest release ^(%REL_VER%^). The next release is offered here.
  goto repair
)
if not defined NEWER (
  echo  You're up to date ^(%HAVE%^).
  goto repair
)
if not defined ZIP_URL (echo  Release %REL_VER% has no download yet. Nothing was changed. Try again in a few minutes. & goto fail)
if not defined SUMS_URL (echo  Release %REL_VER% has no SHA-256 list, so it can't be checked. Nothing was changed. & goto fail)

echo %CW%  Version %REL_VER% is out. Downloading...%CR%
"%CURL%" -fL --retry 2 -o "%WORK%\%ZIP_NAME%" "%ZIP_URL%" || (echo  The download failed. Nothing was changed. & goto fail)
"%CURL%" -fsSL --retry 2 -o "%WORK%\sums.txt" "%SUMS_URL%" || (echo  The SHA-256 list didn't download. Nothing was changed. & goto fail)
powershell -NoProfile -NonInteractive -Command "$z=Join-Path $env:WORK $env:ZIP_NAME; $want=$null; foreach ($l in [IO.File]::ReadAllLines((Join-Path $env:WORK 'sums.txt'))) { $p=$l.Trim() -split '\s+',2; if ($p.Count -eq 2 -and $p[1].TrimStart('*') -eq $env:ZIP_NAME) { $want=$p[0] } }; if (-not $want) { exit 2 }; if ((Get-FileHash -LiteralPath $z -Algorithm SHA256).Hash -ne $want.ToUpperInvariant()) { exit 1 }" >nul 2>&1
if errorlevel 2 (echo  The SHA-256 list doesn't list %ZIP_NAME%. Nothing was changed. & goto fail)
if errorlevel 1 (echo  The download doesn't match its SHA-256: it was damaged or changed on the way. Nothing was changed. & goto fail)
echo  Checked: the download matches the release's SHA-256.
powershell -NoProfile -NonInteractive -Command "Expand-Archive -LiteralPath (Join-Path $env:WORK $env:ZIP_NAME) -DestinationPath (Join-Path $env:WORK 'new') -Force" || (echo  Couldn't extract the download. Nothing was changed. & goto fail)
set "NEWDIR=%WORK%\new"
for /d %%D in ("%WORK%\new\*") do if exist "%%~D\install.bat" set "NEWDIR=%%~D"
if not exist "%NEWDIR%\install.bat" (echo  The download has no install.bat in it. Nothing was changed. & goto fail)

tasklist /fi "imagename eq SolaceVI.exe" 2>nul | find /i "SolaceVI.exe" >nul && (
  echo  Closing the app so it can be updated...
  taskkill /im SolaceVI.exe >nul 2>&1
  timeout /t 2 /nobreak >nul
)
echo  Updating this folder...
robocopy "%NEWDIR%" "%DEST%." /e /r:2 /w:1 /njh /njs /ndl /nfl /nc /ns /np >nul
if errorlevel 8 (echo  Some files couldn't be replaced. Close the app and the game, then run update.bat again. & goto fail)
echo  This folder now has version %REL_VER%.

:repair
echo.
call "%DEST%install.bat" /update
if errorlevel 1 (
  echo  The tool's folder is up to date, but no game install was found to update.
  echo  Double-click install.bat to install into your game.
)
echo.
echo %CW%  All done.%CR%
rmdir /s /q "%WORK%" >nul 2>&1
pause
endlocal & exit /b 0

:fail
if defined WORK rmdir /s /q "%WORK%" >nul 2>&1
echo.
pause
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
