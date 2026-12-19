<#
  Runs install.bat, update.bat and uninstall.bat for real on Windows (GitHub's windows runner), from a tool folder
  and a game folder whose names have "&" and "(x86)" in them, the paths that break batch files. LOCALAPPDATA and
  APPDATA point into the test folder, so nothing outside it is touched.
#>
$ErrorActionPreference = "Stop"
$root = Join-Path $env:RUNNER_TEMP "obm test"
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
$tool = Join-Path $root "Tool & Stuff (x86)\OutfitBodyManager"
$mods = Join-Path $root "Games (x86) & Co\release\mods"
$bk = Join-Path $root "Games (x86) & Co\release\OutfitBodyManager-backup"
$fake = Join-Path $root "home"
New-Item -ItemType Directory -Force -Path $tool, $mods, "$fake\Local", "$fake\Roaming" | Out-Null
$env:LOCALAPPDATA = "$fake\Local"
$env:APPDATA = "$fake\Roaming"

foreach ($f in "install.bat", "update.bat", "uninstall.bat", "update.cfg", "find_mods.ps1") { Copy-Item -LiteralPath "installer\$f" -Destination (Join-Path $tool $f) }
[IO.File]::WriteAllText("$tool\OutfitBodyManager.asi", "ours-menu")
[IO.File]::WriteAllText("$tool\OutfitBodyManager.exe", "not-really-an-exe")
# update.bat updates whenever the newest release's version differs from version.txt, so version.txt gets the newest
# release's version: update.bat then says "up to date" and goes on to the repair (no release, or no answer: 0.0.0).
$have = "0.0.0"
try { $have = ((Invoke-RestMethod -Headers @{ "User-Agent" = "obm-ci" } "https://api.github.com/repos/relevant3131/outfit-body-manager/releases/latest").tag_name) -replace '^v','' } catch { }
[IO.File]::WriteAllText("$tool\version.txt", $have)

$fails = 0
function Text($p) { if (Test-Path -LiteralPath $p) { [IO.File]::ReadAllText($p) } else { $null } }
function Check($what, $ok) {
  if ($ok) { Write-Host "  ok    $what" } else { Write-Host "  FAIL  $what"; $script:fails++ }
}
function Run($cmdline, $keys) {
  Push-Location $tool
  try { $out = ($keys | & cmd.exe /d /c $cmdline 2>&1 | Out-String) } finally { Pop-Location }
  Write-Host "----- $cmdline -----"; Write-Host $out
  return $out
}

# 1. No ViceHook anywhere: it says what's needed and where to get it, and installs nothing.
$out = Run "install.bat /nopause" "N`r`n`r`n"
Check "without ViceHook: it says ViceHook is needed" ($out -match "ViceHook isn't installed")
Check "without ViceHook: it names the download page" ($out -match "github.com/0x000NULL/vicehook/releases/latest")
Check "without ViceHook: nothing installed" (-not (Test-Path "$mods\OutfitBodyManager.asi"))

# 2. ViceHook in the mods folder, with the 1.0 menu and the Kerosene build 1.0 installed: the folder given as an argument.
[IO.File]::WriteAllText("$mods\ViceHook.dll", "vicehook")
[IO.File]::WriteAllText("$mods\OutfitManager.asi", "old-addon")
[IO.File]::WriteAllText("$mods\Kerosene.asi", "ours-kerosene kerosene.bodyshape.set")
$out = Run "install.bat `"$mods`"" "YNN"
Check "install.bat finished" ($out -match "Done: installed into 1 mods folder")
Check "OutfitBodyManager.asi in the mods folder" ((Text "$mods\OutfitBodyManager.asi") -eq "ours-menu")
Check "the 1.0 menu moved to the backup" ((-not (Test-Path "$mods\OutfitManager.asi")) -and ((Text "$bk\OutfitManager.asi") -eq "old-addon"))
Check "Kerosene moved to the backup (asked)" ((-not (Test-Path "$mods\Kerosene.asi")) -and ((Text "$bk\Kerosene.asi") -like "ours-kerosene*"))
Check "ViceHook left alone" ((Text "$mods\ViceHook.dll") -eq "vicehook")
$installs = @((Text "$fake\Local\OutfitBodyManager\installs.txt") -split "`r?`n")
Check "installs.txt records the folder" ($installs -contains $mods)
$cfg = try { Text "$fake\Roaming\OutfitBodyManager\config.json" | ConvertFrom-Json } catch { $null }
Check "app config points at the game" ($cfg.game_folder -eq $mods)
Check "Start menu shortcut made" (Test-Path (Join-Path ([Environment]::GetFolderPath('Programs')) 'Outfit and Body Manager.lnk'))

# 3. Setup.exe's run: found from installs.txt, no questions.
$out = Run "install.bat /fromsetup /nopause" ""
Check "install.bat /fromsetup finished without the shortcut and open questions" (($out -match "Done: installed") -and ($out -notmatch "shortcut on your Desktop") -and ($out -notmatch "Open Outfit"))

# 4. An official Kerosene the player put back: update.bat leaves it (and says so), and repairs the menu.
[IO.File]::WriteAllText("$mods\Kerosene.asi", "official")
Remove-Item -LiteralPath "$mods\OutfitBodyManager.asi"
$out = Run "update.bat" ""
if ($out -match "Couldn't reach GitHub" -or $out -match "had no release in it") {
  Write-Host "  (GitHub's API gave no release to the runner, so update.bat's repair step is run directly)"
  $out = Run "install.bat /update" ""
} else {
  Check "update.bat saw it is up to date" ($out -match "up to date")
}
Check "update repaired the mods folder" ((Text "$mods\OutfitBodyManager.asi") -eq "ours-menu")
Check "update left the player's own Kerosene (and said so)" (((Text "$mods\Kerosene.asi") -eq "official") -and ($out -match "Kerosene.asi is in"))

# 5. Uninstall.
$out = Run "uninstall.bat" "Y"
Check "uninstall removed OutfitBodyManager.asi" (-not (Test-Path "$mods\OutfitBodyManager.asi"))
Check "uninstall left ViceHook" (Test-Path "$mods\ViceHook.dll")

if ($fails) { Write-Host "$fails check(s) failed"; exit 1 }
Write-Host "all installer checks passed"
