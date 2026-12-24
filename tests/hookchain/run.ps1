# Builds a stand-in ViceHook.dll from menu\sdk\vicehook\ViceHook.def (stubs), the test program, and runs it on the built
# menu\build\OutfitBodyManager.asi. Needs the MSVC tools on PATH (a VS developer prompt).
$ErrorActionPreference = "Stop"
$root = Resolve-Path "$PSScriptRoot\..\.."
$work = Join-Path $env:RUNNER_TEMP "hookchain"
if (-not $env:RUNNER_TEMP) { $work = Join-Path $env:TEMP "hookchain" }
New-Item -ItemType Directory -Force $work | Out-Null
$names = Get-Content "$root\menu\sdk\vicehook\ViceHook.def" | Where-Object { $_ -match '^\s+[A-Za-z_]\w*\s*$' } | ForEach-Object { $_.Trim() }
$c = ($names | ForEach-Object { "__declspec(dllexport) void* $_(void) { return 0; }" }) -join "`n"
Set-Content -Encoding ascii "$work\vicehook_stub.c" $c
Push-Location $work
cl /nologo /LD vicehook_stub.c /Fe:ViceHook.dll | Out-Host
if ($LASTEXITCODE) { throw "stub ViceHook.dll didn't build" }
cl /nologo /EHsc /O2 "$root\tests\hookchain\hookchain.cpp" /Fe:hookchain.exe | Out-Host
if ($LASTEXITCODE) { throw "hookchain.exe didn't build" }
Copy-Item "$root\menu\build\OutfitBodyManager.asi" . -Force
Copy-Item OutfitBodyManager.asi SecondCopy.asi -Force
# Snow at Your Feet off, as a player would: its thread waits for the game, and the test unloads the first copy under it
New-Item -ItemType Directory -Force OutfitBodyManager | Out-Null
Set-Content -Encoding ascii OutfitBodyManager\snow_feet.off ""
.\hookchain.exe OutfitBodyManager.asi SecondCopy.asi
$r = $LASTEXITCODE
Pop-Location
if ($r) { throw "the hook chain test failed" }
