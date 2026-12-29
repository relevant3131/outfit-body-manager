@echo off
title VI:MP with clothes on
rem Opens VI:MP so that clothes can be changed on larp-more-better, with your story mode saves in our menu's Story Mode folder.
rem 1. One speed setting of larp-more-better is off for this start only. Nothing on your PC is changed, and story mode keeps its speed.
rem 2. The outfits and characters you saved in story mode are copied to the VI:MP server on this PC. They are only read, never changed
rem    or moved, and the server gives them to nobody but you.
setlocal
chcp 65001 >nul
set "LARP_TTAS_SPINFIX=0"
tasklist /fi "imagename eq vimp.exe" 2>nul | find /i "vimp.exe" >nul
if not errorlevel 1 goto isopen

set "MENU=%APPDATA%\ViMP\server\resources\solacevi"
set /a SETS=0
if not exist "%MENU%\fxmanifest.lua" goto start
if not exist "%MENU%\story" mkdir "%MENU%\story"
if exist "%LOCALAPPDATA%\OutfitBodyManager\installs.txt" for /f "usebackq tokens=1,2* delims=|" %%A in ("%LOCALAPPDATA%\OutfitBodyManager\installs.txt") do if "%%~C"=="" (call :mods "%%~A") else (call :mods "%%~C")
if %SETS%==0 for %%L in (larp-more-better larp) do call :mods "%LOCALAPPDATA%\%%L\mods"
if %SETS%==0 echo No story mode saves were found. The rest works as always.

:start
for %%F in ("%~dp0vimp.exe" "%LOCALAPPDATA%\Programs\VI-MP\vimp.exe" "%ProgramFiles%\VI-MP\vimp.exe" "%USERPROFILE%\Desktop\VI-MP.lnk") do if exist "%%~F" (
  start "" "%%~F"
  exit /b 0
)
echo VI:MP was not found. Put this file in the folder where vimp.exe is, then open it again.
pause
exit /b 1

:isopen
echo VI:MP is open already. Close the game and VI:MP first, then open this file again.
pause
exit /b 1

rem A mods folder with our story mode menu. VI:MP moves mods beside it while you play, and leaves them there after a crash.
:mods
call :saves "%~1\OutfitBodyManager\library"
call :saves "%~1.vimp-saved\OutfitBodyManager\library"
exit /b 0

rem All the saves of a kind go into one file. The numbers left over from another time are emptied.
:saves
if not exist "%~1\" exit /b 0
if %SETS% geq 9 exit /b 0
if %SETS%==0 del /q "%MENU%\story\?-outfits.json" "%MENU%\story\?-both.json" "%MENU%\story\?-bodies.json" >nul 2>&1
set /a SETS+=1
for %%K in (outfits both bodies) do if exist "%~1\%%K\*.json" copy /b /y "%~1\%%K\*.json" "%MENU%\story\%SETS%-%%K.json" >nul
exit /b 0
