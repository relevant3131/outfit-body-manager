@echo off
rem =================================================================================================================
rem  Outfit & Body Manager - updater
rem
rem  Double-click it (the game closed). It updates EVERYTHING:
rem   1. asks GitHub for the newest release of the tool (update.cfg says where). If its version is not the one this folder
rem      has (higher or lower: the releases were renumbered once, so a lower number can be the newer build), it
rem      downloads it and checks it against the release's SHA-256 list before using it (nothing is installed that
rem      doesn't match);
rem   2. replaces this folder's files with the new ones (the app, OutfitBodyManager.asi, the scripts). Your outfits and
rem      body types aren't here (they're in the game's mods folder), so they stay;
rem      update.bat /version 1.3.8.1  (the app's Versions window runs this) gets that version of this same project instead of
rem      the newest stable one, checked the same way;
rem   3. runs install.bat /update: the new OutfitBodyManager.asi into every mods folder installed into before (ViceHook
rem      itself is offered an update when it is older than the menu needs: install.bat, 1.3.3).
rem  Already up to date? It still does step 3, so every install matches this folder (a repair).
rem  Downloads go to %TEMP% through curl.exe (part of Windows 10 1803 and newer). No admin rights.
rem =================================================================================================================
setlocal EnableExtensions DisableDelayedExpansion
rem 1.3.1: run from a PowerShell 7 window, the Windows PowerShell these scripts start would look for its own modules
rem in PowerShell 7's folders (Get-FileHash and Expand-Archive missing): its own folders only.
set "PSModulePath=%ProgramFiles%\WindowsPowerShell\Modules;%SystemRoot%\system32\WindowsPowerShell\v1.0\Modules"
rem It replaces itself, so it runs from a copy in %TEMP%: a batch file changed while it runs goes wrong.
if /i not "%~1"=="/from" (
  copy /y "%~f0" "%TEMP%\obm-update.bat" >nul || (echo Couldn't copy the updater to "%TEMP%". & pause & exit /b 1)
  call "%TEMP%\obm-update.bat" /from "%~dp0" "%~1" "%~2"
  exit /b
)
set "DEST=%~2"
set "WANT="
if /i "%~3"=="/version" set "WANT=%~4"
title Outfit ^& Body Manager - update
echo.
echo  ==========================================================
echo    Outfit ^& Body Manager - update
echo  ==========================================================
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
set "WORK=%TEMP%\obm-update"
if exist "%WORK%" rmdir /s /q "%WORK%"
mkdir "%WORK%"

set "ASK=latest"
if not defined WANT goto ask
powershell -NoProfile -NonInteractive -Command "if ($env:WANT -notmatch '^\d{1,4}(\.\d{1,4}){2,3}$') { exit 1 }" || (set "WANT=" & echo  That isn't a version number. Nothing was changed. & goto fail)
set "ASK=tags/v%WANT%"
:ask
if defined WANT (echo  You have version %HAVE%. Asking GitHub for %WANT%...) else echo  You have version %HAVE%. Asking GitHub for the newest stable version...
"%CURL%" -fsSL --retry 2 -H "Accept: application/vnd.github+json" -H "User-Agent: OutfitBodyManager-updater" -o "%WORK%\release.json" "https://api.github.com/repos/%REPO%/releases/%ASK%"
if errorlevel 1 (
  echo  Couldn't reach GitHub: no internet, or GitHub is down. Nothing was changed. Try again later.
  goto fail
)
set "REL_VER=" & set "ZIP_URL=" & set "ZIP_NAME=" & set "SUMS_URL=" & set "NEWER=" & set "LOWER="
for /f "usebackq tokens=1,* delims==" %%A in (`powershell -NoProfile -NonInteractive -Command "$r=Get-Content -Raw -LiteralPath (Join-Path $env:WORK 'release.json') | ConvertFrom-Json; $v=([string]$r.tag_name) -replace '^v',''; 'REL_VER='+$v; foreach ($a in @($r.assets)) { if ($a.name -like 'OutfitBodyManager-*-portable.zip') { 'ZIP_URL='+$a.browser_download_url; 'ZIP_NAME='+$a.name }; if ($a.name -like 'OutfitBodyManager-*-SHA256SUMS.txt') { 'SUMS_URL='+$a.browser_download_url } }; try { if ([version]($v -replace '-.*$','') -ne [version](($env:HAVE.Trim()) -replace '-.*$','')) { 'NEWER=1' }; if ([version]($v -replace '-.*$','') -lt [version](($env:HAVE.Trim()) -replace '-.*$','')) { 'LOWER=1' } } catch { 'NEWER=1' }"`) do set "%%A=%%B"
if not defined REL_VER (echo  GitHub's answer had no release in it. Nothing was changed. & goto fail)
if not defined NEWER (
  echo  You're up to date ^(%HAVE%^).
  goto repair
)
if defined WANT goto get
if not defined LOWER goto get
echo.
echo  %REL_VER% is the stable, recommended version. You have %HAVE%, which is newer but unstable.
echo  Going back keeps your outfits, characters, settings and codes.
choice /c YN /n /m "  Go back to %REL_VER%? [Y/N] "
if errorlevel 2 (echo  You stay on %HAVE%. & goto repair)
:get
if not defined ZIP_URL (echo  Release %REL_VER% has no download yet. Nothing was changed. Try again in a few minutes. & goto fail)
if not defined SUMS_URL (echo  Release %REL_VER% has no SHA-256 list, so it can't be checked. Nothing was changed. & goto fail)

echo  Getting version %REL_VER%. Downloading...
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

tasklist /fi "imagename eq OutfitBodyManager.exe" 2>nul | find /i "OutfitBodyManager.exe" >nul && (
  echo  Closing the app so it can be updated...
  taskkill /im OutfitBodyManager.exe >nul 2>&1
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
echo  All done.
rmdir /s /q "%WORK%" >nul 2>&1
pause
endlocal & exit /b 0

:fail
if defined WORK rmdir /s /q "%WORK%" >nul 2>&1
echo.
pause
endlocal & exit /b 1
