<#
  Builds a release of Outfit & Body Manager on Windows (the release workflow runs it; it runs on a PC with Visual
  Studio 2022's C++ tools, Python 3.12 and, for Setup.exe, Inno Setup 6 too):

    dist\OutfitBodyManager\                         the folder players get (also what Setup.exe installs)
    dist\OutfitBodyManager-<v>-portable.zip         that folder, zipped (update.bat downloads this one)
    dist\OutfitBodyManager-<v>-Setup.exe            the setup wizard
    dist\OutfitBodyManager-<v>-SHA256SUMS.txt       both files' SHA-256 (update.bat checks against it)

  Steps: Kerosene.asi from Kerosene's source at kerosene\PIN with the services patch, built by Kerosene's own build.bat;
  OutfitManager.asi; the app (PyInstaller); Kerosene's official release zips, checked and unpacked for its installer;
  the scripts, docs and licences.
  Run it from a "x64 Native Tools" prompt, or after ilammy/msvc-dev-cmd (cl.exe and rc.exe on PATH).
#>
param([string]$Version = "")
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root
if (-not $Version) { $Version = (Get-Content VERSION -TotalCount 1).Trim() }
if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "VERSION must be x.y.z (got '$Version')" }
$Pin = @{}
foreach ($l in Get-Content kerosene\PIN) { if ($l -match '^([A-Z_]+)=(.+)$') { $Pin[$Matches[1]] = $Matches[2].Trim() } }

$Dist = Join-Path $Root "dist"
$Stage = Join-Path $Dist "OutfitBodyManager"
$Work = Join-Path $Root "build"
foreach ($d in @($Dist, $Work)) { if (Test-Path $d) { Remove-Item -Recurse -Force $d } }
New-Item -ItemType Directory -Force -Path $Stage, $Work, "$Stage\licenses", "$Stage\kerosene" | Out-Null
function Step($t) { Write-Host ""; Write-Host "==== $t" -ForegroundColor Cyan }
function Run($exe, [string[]]$a) { & $exe @a; if ($LASTEXITCODE -ne 0) { throw "$exe failed ($LASTEXITCODE)" } }

Step "Kerosene $($Pin.VERSION) with the outfit and body services"
$Src = Join-Path $Work "kerosene-src"
Run git @("clone", "--quiet", "https://github.com/ACDevkit/Kerosene.git", $Src)
Run git @("-C", $Src, "checkout", "--quiet", $Pin.COMMIT)
Run git @("-C", $Src, "-c", "user.name=build", "-c", "user.email=build@localhost", "am", "--quiet", (Resolve-Path "kerosene\0001-addon-services-for-outfits-and-body-shape.patch").Path)
Push-Location $Src
# build.bat runs Windows PowerShell 5.1, which mustn't inherit PowerShell 7's module path (it then has no Get-FileHash).
$psmp = $env:PSModulePath
$env:PSModulePath = ""
cmd /c "build.bat" | Out-Host
$env:PSModulePath = $psmp
if ($LASTEXITCODE -ne 0 -or -not (Test-Path "build\Kerosene.asi")) { Pop-Location; throw "Kerosene's build.bat failed" }
Pop-Location
$ka = Join-Path $Src "build\Kerosene.asi"
if (-not (Select-String -Path $ka -Pattern "kerosene.bodyshape.set" -SimpleMatch -Quiet)) { throw "the built Kerosene.asi has no services" }
Copy-Item $ka "$Stage\Kerosene.asi"

Step "OutfitManager.asi $Version"
$parts = $Version.Split('.')
$verBin = "$($parts[0]),$($parts[1]),$($parts[2]),0"
@(
  "// The add-on's version (scripts/build_release.ps1 writes this file from VERSION for each release).",
  "#pragma once", "#define OM_VERSION `"$Version`"", "#define OM_VER_BIN $verBin", "#define OM_VER_STR `"$Version`""
) | Set-Content -Encoding ascii addon\omversion.h
Run rc @("/nologo", "/fo", "$Work\OutfitManager.res", "addon\OutfitManager.rc")
Run cl @("/nologo", "/std:c++17", "/O2", "/EHsc", "/MT", "/LD", "/utf-8", "/W4", "/Brepro", "/D_CRT_SECURE_NO_WARNINGS",
         "/Iaddon", "/Fo$Work\\", "addon\OutfitManager.cpp", "$Work\OutfitManager.res", "/link", "/Brepro",
         "/OUT:$Stage\OutfitManager.asi")
Remove-Item "$Stage\OutfitManager.lib", "$Stage\OutfitManager.exp" -ErrorAction SilentlyContinue

Step "The app $Version"
"VERSION = `"$Version`"" | Set-Content -Encoding ascii app\version.py
Run python @("app\omcore.py")
$vfile = Join-Path $Work "version_info.txt"
@"
VSVersionInfo(ffi=FixedFileInfo(filevers=($verBin), prodvers=($verBin)), kids=[StringFileInfo([StringTable('040904B0', [
  StringStruct('CompanyName', 'Flock'), StringStruct('FileDescription', 'Outfit & Body Manager'),
  StringStruct('FileVersion', '$Version'), StringStruct('InternalName', 'OutfitBodyManager'),
  StringStruct('LegalCopyright', 'MIT License'), StringStruct('OriginalFilename', 'OutfitBodyManager.exe'),
  StringStruct('ProductName', 'Outfit & Body Manager'), StringStruct('ProductVersion', '$Version')])]),
  VarFileInfo([VarStruct('Translation', [1033, 1200])])])
"@ | Set-Content -Encoding utf8 $vfile
Run python @("-m", "PyInstaller", "--noconfirm", "--clean", "--onefile", "--windowed", "--name", "OutfitBodyManager",
             "--icon", (Resolve-Path "assets\icon.ico").Path, "--version-file", $vfile, "--workpath", "$Work\pyi",
             "--specpath", "$Work\pyi", "--distpath", $Stage, "app\outfit_manager.py")

Step "Kerosene's official release $($Pin.VERSION), for its installer"
foreach ($z in @(@($Pin.ZIP_VD, $Pin.SHA_VD, "victory-darner"), @($Pin.ZIP_LARP, $Pin.SHA_LARP, "larp"))) {
  $file = Join-Path $Work $z[0]
  Invoke-WebRequest -UseBasicParsing -Uri "https://github.com/ACDevkit/Kerosene/releases/download/$($Pin.TAG)/$($z[0])" -OutFile $file
  $got = (Get-FileHash $file -Algorithm SHA256).Hash.ToLowerInvariant()
  if ($got -ne $z[1]) { throw "$($z[0]): SHA-256 $got, expected $($z[1])" }
  Expand-Archive -LiteralPath $file -DestinationPath "$Stage\kerosene\$($z[2])" -Force
}
Copy-Item "$Stage\kerosene\victory-darner\licenses\*" "$Stage\licenses\" -Force
Copy-Item "$Stage\kerosene\larp\licenses\*" "$Stage\licenses\" -Force

Step "Scripts, docs and licences"
foreach ($f in @("install.bat", "update.bat", "uninstall.bat", "update.cfg")) { Copy-Item "installer\$f" $Stage }
$Version | Set-Content -Encoding ascii "$Stage\version.txt"
Copy-Item docs\README.txt "$Stage\README.txt"
Copy-Item CHANGELOG.md "$Stage\CHANGELOG.md"
Copy-Item LICENSE "$Stage\licenses\OutfitBodyManager-LICENSE.txt"
Copy-Item NOTICE.md "$Stage\licenses\NOTICE.md"

Step "Packages"
$zip = Join-Path $Dist "OutfitBodyManager-$Version-portable.zip"
Compress-Archive -Path $Stage -DestinationPath $zip -CompressionLevel Optimal
$files = @($zip)
$iscc = (Get-Command iscc -ErrorAction SilentlyContinue).Source
if (-not $iscc) { $iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" }
if (Test-Path $iscc) {
  Run $iscc @("/Q", "/DAppVersion=$Version", "/DSourceDir=$Stage", "installer\setup.iss")
  $files += (Join-Path $Dist "OutfitBodyManager-$Version-Setup.exe")
} else { Write-Warning "Inno Setup isn't installed: no Setup.exe this time" }
$sums = foreach ($f in $files) { "{0}  {1}" -f (Get-FileHash $f -Algorithm SHA256).Hash.ToLowerInvariant(), (Split-Path $f -Leaf) }
[IO.File]::WriteAllLines((Join-Path $Dist "OutfitBodyManager-$Version-SHA256SUMS.txt"), [string[]]$sums)
Write-Host ""
Get-ChildItem $Dist -File | Format-Table Name, Length
