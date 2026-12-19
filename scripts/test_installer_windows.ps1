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

foreach ($f in "install.bat", "update.bat", "uninstall.bat", "update.cfg") { Copy-Item -LiteralPath "installer\$f" -Destination (Join-Path $tool $f) }
[IO.File]::WriteAllText("$tool\OutfitManager.asi", "ours-addon")
[IO.File]::WriteAllText("$tool\Kerosene.asi", "ours-kerosene kerosene.bodyshape.set")
[IO.File]::WriteAllText("$tool\OutfitBodyManager.exe", "not-really-an-exe")
[IO.File]::WriteAllText("$tool\version.txt", "99.0.0")   # update.bat: "up to date", so it goes on to the repair
[IO.File]::WriteAllText("$mods\Kerosene.asi", "official")
foreach ($pkg in "victory-darner", "larp") {
  New-Item -ItemType Directory -Force -Path "$tool\kerosene\$pkg" | Out-Null
  $stub = "@echo off`r`nsetlocal EnableDelayedExpansion`r`nset `"M=$mods`"`r`n" +
          "if /i `"%~1`"==`"/list`" (echo KEROSENE-INSTALL^|larp^|larp^|^|!M!^|0.14.0) else echo [stub $pkg installer] %*`r`nexit /b 0`r`n"
  [IO.File]::WriteAllText("$tool\kerosene\$pkg\install.bat", $stub)
}

$fails = 0
function Text($p) { if (Test-Path -LiteralPath $p) { [IO.File]::ReadAllText($p) } else { $null } }
function Check($what, $ok) {
  if ($ok) { Write-Host "  ok    $what" } else { Write-Host "  FAIL  $what"; $script:fails++ }
}
function Run($script, $keys) {
  Push-Location $tool
  try { $out = ($keys | & cmd.exe /d /c $script 2>&1 | Out-String) } finally { Pop-Location }
  Write-Host "----- $script -----"; Write-Host $out
  return $out
}

$out = Run "install.bat" "2NN"
Check "install.bat finished" ($out -match "Done: installed into 1 mods folder")
Check "OutfitManager.asi in the mods folder" ((Text "$mods\OutfitManager.asi") -eq "ours-addon")
Check "Kerosene.asi replaced with ours" ((Text "$mods\Kerosene.asi") -like "ours-kerosene*")
Check "official Kerosene.asi kept" ((Text "$mods\..\Kerosene-backup\Kerosene-official.asi") -eq "official")
$installs = @((Text "$fake\Local\OutfitBodyManager\installs.txt") -split "`r?`n")
Check "installs.txt records the folder" ($installs -contains "larp|$mods|$mods")
$cfg = try { Text "$fake\Roaming\OutfitBodyManager\config.json" | ConvertFrom-Json } catch { $null }
Check "app config points at the game" ($cfg.game_folder -eq $mods)
Check "Start menu shortcut made" (Test-Path (Join-Path ([Environment]::GetFolderPath('Programs')) 'Outfit and Body Manager.lnk'))

$out = Run "install.bat /fromsetup /nopause" "2"
Check "install.bat /fromsetup finished without the shortcut and open questions" (($out -match "Done: installed") -and ($out -notmatch "shortcut on your Desktop") -and ($out -notmatch "Open Outfit"))

Remove-Item -LiteralPath "$mods\OutfitManager.asi"
$out = Run "update.bat" ""
if ($out -match "Couldn't reach GitHub") {
  Write-Host "  (GitHub's API refused the runner, so update.bat's repair step is run directly)"
  $out = Run "install.bat /update" ""
} else {
  Check "update.bat saw it is up to date" ($out -match "up to date")
}
Check "update ran the larp installer for the recorded folder" ($out -match "stub larp installer\] `"")
Check "update repaired the mods folder" (Test-Path "$mods\OutfitManager.asi")

$out = Run "uninstall.bat" "Y"
Check "uninstall removed OutfitManager.asi" (-not (Test-Path "$mods\OutfitManager.asi"))
Check "uninstall put the official Kerosene.asi back" ((Text "$mods\Kerosene.asi") -eq "official")

if ($fails) { Write-Host "$fails check(s) failed"; exit 1 }
Write-Host "all installer checks passed"
