<#
  Runs install.bat, update.bat and uninstall.bat for real on Windows (GitHub's windows runner), from a tool folder
  and a game folder whose names have "&" and "(x86)" in them, the paths that break batch files. Kerosene's installers
  are replaced by stubs that only answer /list, so nothing outside the test folders is touched.
#>
$ErrorActionPreference = "Stop"
$root = Join-Path $env:RUNNER_TEMP "obm test"
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
$tool = Join-Path $root "Tool & Stuff (x86)\OutfitBodyManager"
$mods = Join-Path $root "Games (x86) & Co\release\mods"
$fake = Join-Path $root "home"
New-Item -ItemType Directory -Force -Path $tool, $mods, "$fake\Local", "$fake\Roaming" | Out-Null
$env:LOCALAPPDATA = "$fake\Local"
$env:APPDATA = "$fake\Roaming"

Copy-Item installer\install.bat, installer\update.bat, installer\uninstall.bat, installer\update.cfg $tool
Set-Content -NoNewline "$tool\OutfitManager.asi" "ours-addon"
Set-Content -NoNewline "$tool\Kerosene.asi" "ours-kerosene kerosene.bodyshape.set"
Set-Content -NoNewline "$tool\OutfitBodyManager.exe" "not-really-an-exe"
Set-Content -NoNewline "$tool\version.txt" "99.0.0"   # update.bat: "up to date", so it goes on to the repair
Set-Content -NoNewline "$mods\Kerosene.asi" "official"
foreach ($pkg in "victory-darner", "larp") {
  New-Item -ItemType Directory -Force -Path "$tool\kerosene\$pkg" | Out-Null
  $stub = "@echo off`r`nsetlocal EnableDelayedExpansion`r`nset `"M=$mods`"`r`n" +
          "if /i `"%~1`"==`"/list`" (echo KEROSENE-INSTALL^|vicehook^|$pkg^|^|!M!^|0.14.0) else echo [stub $pkg installer] %*`r`nexit /b 0`r`n"
  [IO.File]::WriteAllText("$tool\kerosene\$pkg\install.bat", $stub)
}

$fails = 0
function Check($what, $ok) {
  if ($ok) { Write-Host "  ok    $what" } else { Write-Host "  FAIL  $what"; $script:fails++ }
}
function Run($script, $keys) {
  Push-Location $tool
  try { $out = ($keys | & cmd.exe /d /c $script 2>&1 | Out-String) } finally { Pop-Location }
  Write-Host "----- $script -----"; Write-Host $out
  return $out
}

Write-Host "Tool folder:"; Get-ChildItem -LiteralPath $tool | ForEach-Object { Write-Host "  $($_.Name)" }
Push-Location $tool; Write-Host "cmd sees cd as:"; & cmd.exe /d /c cd; & cmd.exe /d /c "dir /b"; Pop-Location
[IO.File]::WriteAllText("$tool\probe.bat", "@echo off`r`necho dp0=[%~dp0]`r`ncd /d `"%~dp0`"`r`necho cd=[%CD%]`r`nif exist `"OutfitManager.asi`" (echo found) else echo NOT found`r`n")
Push-Location $tool; & cmd.exe /d /c probe.bat; Pop-Location
$out = Run "install.bat" "2NN"
Check "install.bat finished" ($out -match "Done: installed into 1 mods folder")
Check "OutfitManager.asi in the mods folder" ((Get-Content -Raw "$mods\OutfitManager.asi") -eq "ours-addon")
Check "Kerosene.asi replaced with ours" ((Get-Content -Raw "$mods\Kerosene.asi") -like "ours-kerosene*")
Check "official Kerosene.asi kept" ((Get-Content -Raw "$mods\..\Kerosene-backup\Kerosene-official.asi") -eq "official")
$installs = Get-Content "$fake\Local\OutfitBodyManager\installs.txt"
Check "installs.txt records the folder" ($installs -contains "larp|$mods|$mods")
$cfg = Get-Content -Raw "$fake\Roaming\OutfitBodyManager\config.json" | ConvertFrom-Json
Check "app config points at the game" ($cfg.game_folder -eq $mods)
Check "Start menu shortcut made" (Test-Path (Join-Path ([Environment]::GetFolderPath('Programs')) 'Outfit and Body Manager.lnk'))

$out = Run "install.bat /fromsetup /nopause" "2"
Check "install.bat /fromsetup finished without the shortcut and open questions" (($out -match "Done: installed") -and ($out -notmatch "shortcut on your Desktop") -and ($out -notmatch "Open Outfit"))

Remove-Item "$mods\OutfitManager.asi"
$out = Run "update.bat" ""
if ($out -match "Couldn't reach GitHub") {
  Write-Host "  (GitHub's API refused the runner, so update.bat's repair step is run directly)"
  $out = Run "install.bat /update" ""
} else {
  Check "update.bat saw it is up to date" ($out -match "up to date")
}
Check "update repaired the mods folder" (Test-Path "$mods\OutfitManager.asi")

$out = Run "uninstall.bat" "Y"
Check "uninstall removed OutfitManager.asi" (-not (Test-Path "$mods\OutfitManager.asi"))
Check "uninstall put the official Kerosene.asi back" ((Get-Content -Raw "$mods\Kerosene.asi") -eq "official")

if ($fails) { Write-Host "$fails check(s) failed"; exit 1 }
Write-Host "all installer checks passed"
