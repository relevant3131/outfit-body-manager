<#
  Builds a release of SolaceVI on Windows (the release workflow runs it; it runs on a PC with Visual
  Studio 2022's C++ tools, Python 3.12 and, for Setup.exe, Inno Setup 6 too):

    dist\SolaceVI\                         the folder players get (also what Setup.exe installs)
    dist\SolaceVI-<v>-portable.zip         that folder, zipped (update.bat downloads this one)
    dist\SolaceVI-<v>-Setup.exe            the setup wizard
    dist\SolaceVI-<v>-SHA256SUMS.txt       both files' SHA-256 (update.bat checks against it)
    dist\for-older-versions\                       the zip and its SHA-256 by the mod's old name, for the updater of 1.4.3 and before

  Steps: SolaceVI.asi (the in-game menu, menu\build.bat's way); the app (PyInstaller); the scripts, docs and
  licences. Nothing is downloaded here; install.bat offers to download ViceHook on the player's PC
  (get_vicehook.ps1). Run it from a "x64 Native Tools" prompt, or after ilammy/msvc-dev-cmd (cl.exe, lib.exe and rc.exe on PATH).
#>
param([string]$Version = "")
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root
if (-not $Version) { $Version = (Get-Content VERSION -TotalCount 1).Trim() }
# 2.0.0: or x.y.z-beta.n. File names have it like that; everywhere it's read by a player it's "x.y.z beta n" ($Shown).
if ($Version -notmatch '^\d+\.\d+\.\d+(-beta\.\d+(\.\d+)?)?$') { throw "VERSION must be x.y.z, x.y.z-beta.n or x.y.z-beta.n.m (got '$Version')" }
$Shown = $Version -replace '-beta\.', ' beta '
$Dist = Join-Path $Root "dist"
$Stage = Join-Path $Dist "SolaceVI"
$Work = Join-Path $Root "build"
foreach ($d in @($Dist, $Work)) { if (Test-Path $d) { Remove-Item -Recurse -Force $d } }
New-Item -ItemType Directory -Force -Path $Stage, $Work, "$Stage\licenses" | Out-Null
function Step($t) { Write-Host ""; Write-Host "==== $t" -ForegroundColor Cyan }
function Run($exe, [string[]]$a) { & $exe @a; if ($LASTEXITCODE -ne 0) { throw "$exe failed ($LASTEXITCODE)" } }

Step "SolaceVI.asi $Shown"
$parts = ($Version -split '-')[0].Split('.')
$verBin = "$($parts[0]),$($parts[1]),$($parts[2]),0"
$Build = if ($env:GITHUB_SHA) { $env:GITHUB_SHA.Substring(0, 7) } else { "" }  # 1.3.9: the log says which test build it is
@(
  "// The tool's version (scripts/build_release.ps1 writes this file from VERSION for each release).",
  "#pragma once", "#define OM_VERSION `"$Shown`"", "#define OM_VER_BIN $verBin", "#define OM_VER_STR `"$Shown`"",
  "#define OM_BUILD `"$Build`"  // the commit it was built from, on GitHub"
) | Set-Content -Encoding ascii menu\src\omversion.h
Push-Location menu
cmd /c "build.bat" | Out-Host
$built = $LASTEXITCODE -eq 0 -and (Test-Path "build\SolaceVI.asi")
Pop-Location
if (-not $built) { throw "menu\build.bat failed" }
Copy-Item "menu\build\SolaceVI.asi" "$Stage\SolaceVI.asi"

Step "The app $Shown"
"VERSION = `"$Shown`"" | Set-Content -Encoding ascii app\version.py
Run python @("app\omcore.py")
$vfile = Join-Path $Work "version_info.txt"
@"
VSVersionInfo(ffi=FixedFileInfo(filevers=($verBin), prodvers=($verBin)), kids=[StringFileInfo([StringTable('040904B0', [
  StringStruct('CompanyName', 'SolaceVI'), StringStruct('FileDescription', 'SolaceVI'),
  StringStruct('FileVersion', '$Shown'), StringStruct('InternalName', 'SolaceVI'),
  StringStruct('LegalCopyright', 'SolaceVI License, all rights reserved'), StringStruct('OriginalFilename', 'SolaceVI.exe'),
  StringStruct('ProductName', 'SolaceVI'), StringStruct('ProductVersion', '$Shown')])]),
  VarFileInfo([VarStruct('Translation', [1033, 1200])])])
"@ | Set-Content -Encoding utf8 $vfile
# 1.3.1: one folder (the exe beside its _internal folder), not one self-unpacking exe. Windows Defender took the 1.3.1
# test build's Setup.exe for a trojan; a one-file app that unpacks itself to a temporary folder and runs from there is
# what its guesses most often catch.
# 2.0.0: the app's pictures and lettering (app\glass.py, app\stage.py) go beside it, in assets.
Run python @("-m", "PyInstaller", "--noconfirm", "--clean", "--onedir", "--windowed", "--name", "SolaceVI",
             "--icon", (Resolve-Path "assets\icon.ico").Path, "--add-data", "$((Resolve-Path "app\assets").Path);assets",
             "--add-data", "$((Resolve-Path "menu\assets\Sora-Medium.ttf").Path);assets", "--add-data", "$((Resolve-Path "menu\assets\Sora-Bold.ttf").Path);assets",
             "--add-data", "$((Resolve-Path "menu\assets\Onest-Medium.ttf").Path);assets", "--add-data", "$((Resolve-Path "menu\assets\Onest-Bold.ttf").Path);assets",
             "--add-data", "$Root\languages;languages",  # 2.0.0: the menu's language files
             "--exclude-module", "PIL._avif", "--exclude-module", "PIL._webp",
             "--version-file", $vfile, "--workpath", "$Work\pyi",
             "--specpath", "$Work\pyi", "--distpath", "$Work\pyidist", "app\solacevi_app.py")
Copy-Item "$Work\pyidist\SolaceVI\*" $Stage -Recurse -Force
foreach ($f in Get-ChildItem "languages\*.po") { if (-not (Test-Path "$Stage\_internal\languages\$($f.Name)")) { throw "$($f.Name) isn't in the app" } }

Step "Scripts, docs and licences"
foreach ($f in @("install.bat", "update.bat", "uninstall.bat", "update.cfg", "choose_mods.ps1", "tidy_installs.ps1", "carry_over.ps1", "get_vicehook.ps1", "BEFORE-YOU-INSTALL.txt", "runners.json", "install.sh")) { Copy-Item "installer\$f" $Stage }
# 1.3.5: the Linux installer (install.sh runs runners.py with the system's python3) and its steps
Copy-Item app\runners.py "$Stage\runners.py"
Copy-Item docs\LINUX.txt "$Stage\LINUX.txt"
$Shown | Set-Content -Encoding ascii "$Stage\version.txt"
Copy-Item docs\README.txt "$Stage\README.txt"
Copy-Item CHANGELOG.md "$Stage\CHANGELOG.md"
Copy-Item LICENSE "$Stage\licenses\SolaceVI-LICENSE.txt"
Copy-Item NOTICE.md "$Stage\licenses\NOTICE.md"
Copy-Item menu\engine\LICENSE "$Stage\licenses\Engine-LICENSE.txt"
Copy-Item menu\engine\THIRD-PARTY.txt "$Stage\licenses\Engine-THIRD-PARTY.txt"
Copy-Item menu\sdk\vicehook\LICENSE "$Stage\licenses\ViceHook-LICENSE.txt"
Copy-Item menu\sdk\vicehook\LICENSE-nativedb "$Stage\licenses\NativeDB-LICENSE.txt"
Copy-Item menu\assets\Sora-OFL.txt "$Stage\licenses\Sora-OFL.txt"
Copy-Item menu\assets\Onest-OFL.txt "$Stage\licenses\Onest-OFL.txt"
Run python @("-c", "import importlib.metadata as m, shutil, sys; shutil.copy(next(f.locate() for f in m.files('pillow') if f.name == 'LICENSE'), sys.argv[1])", "$Stage\licenses\Pillow-LICENSE.txt")

Step "ViceHook, in the download (1.3.3)"
# Nate: "add an updated version of vicehook to our install/update". The newest official ViceHook, checked against its
# published SHA-256, goes in the package's vicehook folder; install.bat and update.bat put it in from there (no download
# on the player's PC). A ViceHook GitHub won't give is no reason to stop the build: the installer then downloads it.
& powershell -NoProfile -ExecutionPolicy Bypass -File "installer\get_vicehook.ps1" -DownloadTo (Join-Path $Stage "vicehook")
if ($LASTEXITCODE -ne 0) { Write-Host "  (ViceHook isn't in this package: the installer downloads it)" }

Step "Packages"
$zip = Join-Path $Dist "SolaceVI-$Version-portable.zip"
Compress-Archive -Path $Stage -DestinationPath $zip -CompressionLevel Optimal
$files = @($zip)
$iscc = (Get-Command iscc -ErrorAction SilentlyContinue).Source
if (-not $iscc) { $iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" }
if (Test-Path $iscc) {
  Run $iscc @("/Q", "/DAppVersion=$Version", "/DSourceDir=$Stage", "installer\setup.iss")
  $files += (Join-Path $Dist "SolaceVI-$Version-Setup.exe")
} else { Write-Warning "Inno Setup isn't installed: no Setup.exe this time" }
$sums = foreach ($f in $files) { "{0}  {1}" -f (Get-FileHash $f -Algorithm SHA256).Hash.ToLowerInvariant(), (Split-Path $f -Leaf) }
[IO.File]::WriteAllLines((Join-Path $Dist "SolaceVI-$Version-SHA256SUMS.txt"), [string[]]$sums)
# 2.0.0: the app and update.bat of 1.4.3 and before only know the download by the mod's old name. The same zip once more, called that, and
# its SHA-256: with these two on a release's page they can still update, without them they never hear of it.
$Older = Join-Path $Dist "for-older-versions"
New-Item -ItemType Directory -Force -Path $Older | Out-Null
Copy-Item $zip (Join-Path $Older "OutfitBodyManager-$Version-portable.zip")
[IO.File]::WriteAllText((Join-Path $Older "OutfitBodyManager-$Version-SHA256SUMS.txt"), ("{0}  {1}`r`n" -f ($sums[0] -split ' ')[0], "OutfitBodyManager-$Version-portable.zip"))
Write-Host ""
Get-ChildItem $Dist -File | Format-Table Name, Length
