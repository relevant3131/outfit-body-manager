@echo off
title VI:MP with clothes on
rem Opens VI:MP with one speed setting of larp-more-better switched off, so VI:MP lets you change clothes.
rem It counts for this start only. Nothing on your PC is changed, and story mode keeps its speed.
setlocal
set "LARP_TTAS_SPINFIX=0"
tasklist /fi "imagename eq vimp.exe" 2>nul | find /i "vimp.exe" >nul
if not errorlevel 1 goto isopen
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
