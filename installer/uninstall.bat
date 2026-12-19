@echo off
rem =================================================================================================================
rem  Outfit & Body Manager - uninstaller
rem
rem  Takes OutfitManager.asi out of every mods folder it was installed into, puts Kerosene's own build of Kerosene.asi
rem  back where one was kept, and removes the app's shortcuts. Kerosene itself stays installed.
rem  Your outfits and body types are NOT deleted: they stay in each mods folder's
rem  Kerosene\addons\flock.outfit-body-manager\library folder, so a reinstall finds them again.
rem =================================================================================================================
setlocal EnableExtensions DisableDelayedExpansion
title Outfit ^& Body Manager - uninstall
set "STATE=%LOCALAPPDATA%\OutfitBodyManager"
echo.
echo  This takes Outfit ^& Body Manager out of your game. Your saved outfits and body types are kept.
echo  Close the game first.
echo.
choice /c YN /n /m "  Uninstall now? [Y/N] "
if errorlevel 2 exit /b 0
taskkill /im OutfitBodyManager.exe >nul 2>&1
if exist "%STATE%\installs.txt" for /f "usebackq tokens=1,2* delims=|" %%A in ("%STATE%\installs.txt") do call :remove_from "%%~C"
del /q "%USERPROFILE%\Desktop\Outfit and Body Manager.lnk" >nul 2>&1
powershell -NoProfile -NonInteractive -Command "foreach ($d in @([Environment]::GetFolderPath('Desktop'), [Environment]::GetFolderPath('Programs'))) { Remove-Item -LiteralPath (Join-Path $d 'Outfit and Body Manager.lnk') -ErrorAction SilentlyContinue }" >nul 2>&1
del /q "%STATE%\installs.txt" >nul 2>&1
echo.
echo  Done. To remove the tool's folder too, delete it yourself (it's the one this file is in).
pause
endlocal & exit /b 0

:remove_from
set "M=%~1"
if exist "%M%\OutfitManager.asi" del /q "%M%\OutfitManager.asi" && echo  Removed from "%M%"
if exist "%M%\..\Kerosene-backup\Kerosene-official.asi" (
  copy /y "%M%\..\Kerosene-backup\Kerosene-official.asi" "%M%\Kerosene.asi" >nul && echo  Kerosene's own build put back in "%M%"
)
exit /b 0
