@echo off
rem Outfit & Body Manager - builds OutfitBodyManager.asi (the in-game menu) with Visual Studio's C++ compiler.
rem
rem Run it from a "x64 Native Tools Command Prompt for VS 2022" (or after vcvars64.bat). The release script
rem (scripts\build_release.ps1) builds it the same way. Output: menu\build\OutfitBodyManager.asi
rem Needs nothing else: the ViceHook SDK it links against is in menu\sdk\vicehook, the engine in menu\engine.
setlocal EnableExtensions
cd /d "%~dp0"
where cl >nul 2>&1 || (echo cl.exe isn't on PATH: open a "x64 Native Tools Command Prompt for VS 2022" first. & exit /b 1)
if not exist build mkdir build
rem 2.0.0: the languages: every file in languages\ goes into the menu, numbered from 600 (menu\src\lang.cpp)
set N=600
> src\languages.rc echo // The languages, one line a file. Written by the build.
for %%f in (..\languages\*.po) do call :language "%%~nxf"
lib /nologo /machine:x64 /def:sdk\vicehook\ViceHook.def /out:build\ViceHook.lib >nul || (echo Couldn't make ViceHook.lib & exit /b 1)
rc /nologo /i src /fo build\OutfitBodyManager.res src\OutfitBodyManager.rc || exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS /Isdk\vicehook\inc /Iengine\src /Isrc ^
   /Fobuild\ src\*.cpp engine\src\*.cpp build\OutfitBodyManager.res ^
   /link /Brepro /LIBPATH:build ViceHook.lib user32.lib gdi32.lib /OUT:build\OutfitBodyManager.asi > build\cl.log 2>&1
if errorlevel 1 (type build\cl.log & echo. & echo The build failed: build\cl.log has the compiler's messages. & exit /b 1)
del /q build\OutfitBodyManager.lib build\OutfitBodyManager.exp >nul 2>&1
echo Built menu\build\OutfitBodyManager.asi
exit /b 0
:language
>> src\languages.rc echo %N% RCDATA "../../languages/%~1"
set /a N+=1
exit /b 0
