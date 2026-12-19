@echo off
rem =================================================================================================================
rem  Outfit & Body Manager - uninstaller
rem
rem  Takes OutfitBodyManager.asi (and the 1.0 menu, OutfitManager.asi) out of every mods folder it was installed into
rem  and removes the app's shortcuts. ViceHook stays installed. Anything install.bat moved out (Kerosene, for one) stays
rem  in the OutfitBodyManager-backup folder next to the mods folder: copy it back if you want it.
rem  Your outfits and body types are NOT deleted: they stay in each mods folder's OutfitBodyManager\library folder, so
rem  a reinstall finds them again.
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
rem installs.txt: a mods folder per line (1.0 wrote "package|argument|mods folder": the last field)
if exist "%STATE%\installs.txt" for /f "usebackq tokens=1,2* delims=|" %%A in ("%STATE%\installs.txt") do call :remove_from "%%~A" "%%~C"
del /q "%USERPROFILE%\Desktop\Outfit and Body Manager.lnk" >nul 2>&1
powershell -NoProfile -NonInteractive -Command "foreach ($d in @([Environment]::GetFolderPath('Desktop'), [Environment]::GetFolderPath('Programs'))) { Remove-Item -LiteralPath (Join-Path $d 'Outfit and Body Manager.lnk') -ErrorAction SilentlyContinue }" >nul 2>&1
del /q "%STATE%\installs.txt" >nul 2>&1
echo.
echo  Done. To remove the tool's folder too, delete it yourself (it's the one this file is in).
pause
endlocal & exit /b 0

:remove_from
set "M=%~1"
if not "%~2"=="" set "M=%~2"
if exist "%M%\OutfitBodyManager.asi" del /q "%M%\OutfitBodyManager.asi" && echo  Removed from "%M%"
if exist "%M%\OutfitManager.asi" del /q "%M%\OutfitManager.asi"
if exist "%M%\..\OutfitBodyManager-backup\Kerosene.asi" echo  Kerosene, moved out at the install, is in "%M%\..\OutfitBodyManager-backup"
exit /b 0
