<#
  Runs install.bat, update.bat and uninstall.bat for real on Windows (GitHub's windows runner), from a tool folder
  and a game folder whose names have "&" and "(x86)" in them, the paths that break batch files. LOCALAPPDATA and
  APPDATA point into the test folder, so nothing outside it is touched.

  1.1.3: the mods folder is the player's pick (Setup.exe's first page passes it as /mods, or it's asked for), and
  everything goes there only, never into a runner's folder that was only guessed.
#>
$ErrorActionPreference = "Stop"
$root = Join-Path $env:RUNNER_TEMP "obm test"
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
$tool = Join-Path $root "Tool & Stuff (x86)\OutfitBodyManager"
$runner = Join-Path $root "Games (x86) & Co\release"
$mods = Join-Path $runner "mods"
$bk = Join-Path $runner "OutfitBodyManager-backup"
$fake = Join-Path $root "home"
$decoy = Join-Path $fake "Local\larp\mods"  # a runner's mods folder that isn't the one this player's runner loads
New-Item -ItemType Directory -Force -Path $tool, $mods, $decoy, "$fake\Local", "$fake\Roaming" | Out-Null
$env:LOCALAPPDATA = "$fake\Local"
$env:APPDATA = "$fake\Roaming"
$drives = Join-Path $root "drives"
$env:OBM_TEST_DRIVES = "$drives\D;$drives\F"  # stand-in drives for the search for runners (1.3.5), not the PC's own
New-Item -ItemType Directory -Force -Path "$drives\D", "$drives\F" | Out-Null
$state = "$fake\Local\OutfitBodyManager"

foreach ($f in "install.bat", "update.bat", "uninstall.bat", "update.cfg", "choose_mods.ps1", "tidy_installs.ps1", "get_vicehook.ps1", "runners.json") { Copy-Item -LiteralPath "installer\$f" -Destination (Join-Path $tool $f) }
[IO.File]::WriteAllText("$tool\OutfitBodyManager.asi", "ours-menu")
[IO.File]::WriteAllText("$tool\OutfitBodyManager.exe", "not-really-an-exe")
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
  $ErrorActionPreference = "Continue"
  try { $out = ($keys | & cmd.exe /d /c $cmdline 2>&1 | Out-String) } finally { Pop-Location }
  Write-Host "----- $cmdline -----"; Write-Host $out
  return $out
}

# The player's real mods folder: ViceHook, this tool's old menu file, another mod, and a mod an earlier install moved out.
# A decoy runner folder (LARP's) has ViceHook too, which the old installer would have installed into unasked.
[IO.File]::WriteAllText("$mods\ViceHook.dll", "vicehook")
[IO.File]::WriteAllText("$mods\OutfitManager.asi", "old-addon")
[IO.File]::WriteAllText("$mods\OtherMenu.asi", "other-mod")
[IO.File]::WriteAllText("$decoy\ViceHook.dll", "vicehook")
New-Item -ItemType Directory -Force -Path $bk | Out-Null
[IO.File]::WriteAllText("$bk\MovedMenu.asi", "moved-mod")

# 1. Nothing picked (asked, the player stops): nothing anywhere.
$out = Run "install.bat /nopause" "q`r`n"
Check "it asks for the mods folder first" ($out -match "Step 1 of 3: your mods folder")
Check "it lists the mods folders it found" ($out -match [regex]::Escape($decoy))
Check "nothing picked: it says nothing was installed" ($out -match "nothing was installed")
Check "nothing picked: no menu in the real folder" (-not (Test-Path "$mods\OutfitBodyManager.asi"))
Check "nothing picked: no menu in the decoy folder" (-not (Test-Path "$decoy\OutfitBodyManager.asi"))

# 2. A folder that can't be the mods folder (the tool's own) is refused; then the player stops.
$out = Run "install.bat /nopause /mods `"$tool`"" "q`r`n"
Check "the tool's own folder is refused" ($out -match "can't be your mods folder")
Check "refused: nothing installed there" (-not (Test-Path "$tool\OutfitBodyManager\library"))

# 3. Setup.exe's run with the picked folder: there, and only there.
$out = Run "install.bat /fromsetup /nopause /mods `"$mods`"" ""
Check "install.bat finished" ($out -match "Done: installed into")
Check "OutfitBodyManager.asi in the picked folder" ((Text "$mods\OutfitBodyManager.asi") -eq "ours-menu")
Check "nothing in the decoy runner folder" (-not (Test-Path "$decoy\OutfitBodyManager.asi"))
Check "the menu's own folder is made" (Test-Path "$mods\OutfitBodyManager\library\outfits")
Check "this tool's old menu file replaced" (-not (Test-Path "$mods\OutfitManager.asi"))
Check "the other mod left where it is" ((Text "$mods\OtherMenu.asi") -eq "other-mod")
Check "the mod an earlier install moved out is back" (((Text "$mods\MovedMenu.asi") -eq "moved-mod") -and (-not (Test-Path "$bk\MovedMenu.asi")))
Check "ViceHook left alone" ((Text "$mods\ViceHook.dll") -eq "vicehook")
Check "an old ViceHook (no version) is offered an update (1.3.3)" ($out -match "Update ViceHook now")
$installs = @((Text "$state\installs.txt") -split "`r?`n" | Where-Object { $_ })
Check "installs.txt records the picked folder only" (($installs.Count -eq 1) -and ($installs[0] -eq $mods))
$cfg = try { Text "$fake\Roaming\OutfitBodyManager\config.json" | ConvertFrom-Json } catch { $null }
Check "app config points at the picked folder" ($cfg.game_folder -eq $mods)
Check "a first install isn't told about the bug" ((-not (Test-Path "$state\install_fixed.txt")) -and ($out -notmatch "That was a bug"))

# 3b. 1.3.3: the ViceHook a package carries (its vicehook folder), put in with no download, over an old one, and over
#     one the running game holds (moved aside). A Windows DLL with a version stands in for the new ViceHook.
$sysDll = Join-Path $env:WINDIR "System32\version.dll"
$vhB = Join-Path $root "vh-bundle"
New-Item -ItemType Directory -Force -Path "$tool\vicehook", $vhB | Out-Null
Copy-Item -LiteralPath $sysDll -Destination "$tool\vicehook\ViceHook.dll"
[IO.File]::WriteAllText("$vhB\ViceHook.dll", "vicehook")
$vhOut = (& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $tool "get_vicehook.ps1") -ModsFolder $vhB 2>&1 | Out-String)
Check "the carried ViceHook replaced the old one" ((Get-Item "$vhB\ViceHook.dll").Length -eq (Get-Item $sysDll).Length)
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $tool "get_vicehook.ps1") -ModsFolder $vhB -CheckOnly -Need 0.28.1 | Out-Null
Check "the carried ViceHook then counts as new enough" ($LASTEXITCODE -eq 0)
[IO.File]::WriteAllText("$vhB\ViceHook.dll", "vicehook")
$lock = [IO.File]::Open("$vhB\ViceHook.dll", [IO.FileMode]::Open, [IO.FileAccess]::Read, ([IO.FileShare]::Read -bor [IO.FileShare]::Delete))
$vhOut = (& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $tool "get_vicehook.ps1") -ModsFolder $vhB 2>&1 | Out-String)
$lock.Close()
Check "a ViceHook the game holds is moved aside and replaced" (((Get-Item "$vhB\ViceHook.dll").Length -eq (Get-Item $sysDll).Length) -and (Test-Path "$vhB\ViceHook-old-*.bak"))
Remove-Item -LiteralPath "$tool\vicehook" -Recurse -Force
# From here the mods folder's ViceHook is new enough (a Windows DLL with a version), so no ViceHook question comes up.
Copy-Item -LiteralPath $sysDll -Destination "$mods\ViceHook.dll" -Force

# 4. The runner's own folder picked: its mods folder is used.
$out = Run "install.bat /fromsetup /nopause /mods `"$runner`"" ""
Check "the runner's folder means its mods folder" ($out -match ("Your mods folder: " + [regex]::Escape($mods)))

# 5. A player an earlier version installed into the wrong folder: the menu and a save there, the real folder without
#    the menu. It's put right, the saves come over, the wrong copy is taken out on their yes, and they're told.
Remove-Item -LiteralPath "$mods\OutfitBodyManager.asi"
[IO.File]::WriteAllText("$decoy\OutfitBodyManager.asi", "ours-menu-old")
New-Item -ItemType Directory -Force -Path "$decoy\OutfitBodyManager\library\outfits" | Out-Null
[IO.File]::WriteAllText("$decoy\OutfitBodyManager\library\outfits\Saved There.json", "{}")
[IO.File]::WriteAllLines("$state\installs.txt", [string[]]@($decoy))
$out = Run "install.bat /fromsetup /nopause /mods `"$mods`"" "Y`r`n"
Check "victim: the menu is in the picked folder" ((Text "$mods\OutfitBodyManager.asi") -eq "ours-menu")
Check "victim: told it was a bug and it's fixed" ($out -match "That was a bug in the installer, and it's fixed")
Check "victim: the wrong copy taken out" (-not (Test-Path "$decoy\OutfitBodyManager.asi"))
Check "victim: the save there came over" (Test-Path "$mods\OutfitBodyManager\library\outfits\Saved There.json")
Check "victim: the save there stays there too" (Test-Path "$decoy\OutfitBodyManager\library\outfits\Saved There.json")
Check "victim: the game and the app will say so once" ((Test-Path "$state\install_fixed.txt") -and (((Text "$fake\Roaming\OutfitBodyManager\config.json") | ConvertFrom-Json).install_fixed_note -eq $true))
$installs = @((Text "$state\installs.txt") -split "`r?`n" | Where-Object { $_ })
Check "victim: updates go to the picked folder only" (($installs.Count -eq 1) -and ($installs[0] -eq $mods))
Remove-Item -LiteralPath "$state\install_fixed.txt"

# 6. An old menu the running game still has open (it can be renamed, not overwritten): the new one still goes in.
[IO.File]::WriteAllText("$mods\OutfitBodyManager.asi", "old-menu-1.1.0")
$lock = [IO.File]::Open("$mods\OutfitBodyManager.asi", [IO.FileMode]::Open, [IO.FileAccess]::Read, ([IO.FileShare]::Read -bor [IO.FileShare]::Delete))
$out = Run "install.bat /fromsetup /nopause /mods `"$mods`"" ""
$lock.Close()
Check "a running game's old menu is replaced (moved aside)" ((Text "$mods\OutfitBodyManager.asi") -eq "ours-menu")
Check "it says the new menu loads next time" ($out -match "loads the next time you start the game")
Check "a reinstall over the menu isn't told about the bug" (-not (Test-Path "$state\install_fixed.txt"))
$out = Run "install.bat /fromsetup /nopause /mods `"$mods`"" ""
Check "the old menu moved aside is cleared by the next install" (-not (Test-Path "$mods\OutfitBodyManager-old-*.bak"))
$lock = [IO.File]::Open("$mods\OutfitBodyManager.asi", [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
[IO.File]::WriteAllText("$tool\OutfitBodyManager.asi", "ours-menu-2")
$out = Run "install.bat /fromsetup /nopause /mods `"$mods`"" ""
$lock.Close()
[IO.File]::WriteAllText("$tool\OutfitBodyManager.asi", "ours-menu")
Check "a menu that can't be replaced is reported" ($out -match "Couldn't put the new in-game menu")

# 7. A folder typed at the question (no /mods).
$out = Run "install.bat /fromsetup /nopause" "$mods`r`n"
Check "a pasted folder is used" (($out -match "Installing into: ") -and ($out -match "Done: installed"))

# 8. update.bat: the folder the game loaded the menu from, no questions, and the other mods left.
[IO.File]::WriteAllText("$state\loaded.txt", "$mods\OutfitBodyManager.asi|1.1.2`r`n")
Remove-Item -LiteralPath "$mods\OutfitBodyManager.asi"
$out = Run "update.bat" ""
if ($out -match "Couldn't reach GitHub" -or $out -match "had no release in it") {
  Write-Host "  (GitHub's API gave no release to the runner, so update.bat's repair step is run directly)"
  $out = Run "install.bat /update" ""
}
Check "update repaired the loaded folder" ((Text "$mods\OutfitBodyManager.asi") -eq "ours-menu")
Check "update asked nothing" ($out -notmatch "Type a number")
Check "update left the other mods" (((Text "$mods\OtherMenu.asi") -eq "other-mod") -and ((Text "$mods\MovedMenu.asi") -eq "moved-mod"))
Check "update put nothing in the decoy folder" (-not (Test-Path "$decoy\OutfitBodyManager.asi"))

# 8b. 2.0.0: update.bat's own decision, taken from the file and asked with GitHub answers of ours: a beta gets the release it leads up
#     to and what comes after, never an older one; everyone else gets any other version, as before.
$bat = [IO.File]::ReadAllText("$tool\update.bat")
$decide = [regex]::Match($bat, '(?m)-Command "(\$r=Get-Content.*?)"`\)').Groups[1].Value
Check "update.bat's decision can be read" ($decide -match "REL_VER=")
$env:WORK = Join-Path $root "decide"
New-Item -ItemType Directory -Force -Path $env:WORK | Out-Null
foreach ($c in @(@("1.4.3", "v2.0.0", "NEWER=1"), @("1.4.3", "v1.4.3", ""), @("2.0.0 beta 1", "v2.0.0", "NEWER=1"), @("2.0.0 beta 1", "v2.0.1", "NEWER=1"),
                 @("2.0.0 beta 1", "v1.4.3", "AHEAD=1"), @("2.0.0", "v2.0.0", ""), @("1.9.0", "v2.0.0", "NEWER=1"), @("2.0.0", "v1.4.3", "NEWER=1"))) {
  [IO.File]::WriteAllText("$env:WORK\release.json", '{"tag_name":"' + $c[1] + '","assets":[]}')
  $env:HAVE = $c[0]
  $said = (& powershell -NoProfile -NonInteractive -Command $decide | Where-Object { $_ -match "^(NEWER|AHEAD)=" }) -join ","
  Check "on $($c[0]) with $($c[1]) out: $(if ($c[2]) { $c[2] } else { 'nothing' })" ($said -eq $c[2])
}
Remove-Item Env:HAVE, Env:WORK
[IO.File]::WriteAllText("$tool\version.txt", "99.0.0 beta 1")
$out = Run "update.bat" ""
if ($out -notmatch "Couldn't reach GitHub" -and $out -notmatch "had no release in it") {
  Check "a beta ahead of the newest release keeps its files and says so" (($out -match "ahead of the newest release") -and ((Text "$mods\OutfitBodyManager.asi") -eq "ours-menu"))
}
[IO.File]::WriteAllText("$tool\version.txt", $have)

# 9. Uninstall.
$out = Run "uninstall.bat" "Y"
Check "uninstall removed OutfitBodyManager.asi" (-not (Test-Path "$mods\OutfitBodyManager.asi"))
Check "uninstall left ViceHook and the other mods" ((Test-Path "$mods\ViceHook.dll") -and (Test-Path "$mods\OtherMenu.asi"))

# 9b. 1.3.3: -CheckOnly on a ViceHook.dll with no version (too old to have one): older
[IO.File]::WriteAllText("$mods\ViceHook.dll", "vicehook")
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $tool "get_vicehook.ps1") -ModsFolder $mods -CheckOnly -Need 0.28.1 | Out-Null
Check "a ViceHook with no version counts as older than 0.28.1" ($LASTEXITCODE -eq 2)

# 10. get_vicehook.ps1 for real: ViceHook's newest release downloaded, checked against its SHA-256, and ViceHook.dll put
#     into the folder given, only there (not into a runner's folder it would find), with no menu of its own.
$vhMods = Join-Path $root "Vice (x86) & Hook\mods"
New-Item -ItemType Directory -Force -Path $vhMods | Out-Null
Remove-Item -LiteralPath "$decoy\ViceHook.dll"
$vhOut = (& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $tool "get_vicehook.ps1") -ModsFolder $vhMods 2>&1 | Out-String)
Write-Host "----- get_vicehook.ps1 -----"; Write-Host $vhOut
if ($vhOut -match "Couldn't get ViceHook" -and $vhOut -match "(403|rate limit|Unable to connect|could not be resolved)") {
  Write-Host "  (GitHub refused the runner, so the ViceHook download isn't checked this run)"
} else {
  Check "get_vicehook.ps1 checked the download's SHA-256" ($vhOut -match "matches ViceHook's SHA-256")
  Check "get_vicehook.ps1 put ViceHook.dll into the folder given" (Test-Path (Join-Path $vhMods "ViceHook.dll"))
  Check "ViceHook was installed with no menu of its own" (-not (Test-Path (Join-Path $vhMods "ViceMenu.asi")))
  Check "ViceHook went nowhere else" (-not (Test-Path "$decoy\ViceHook.dll"))
  & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $tool "get_vicehook.ps1") -ModsFolder $vhMods -CheckOnly -Need 0.28.1 | Out-Null
  Check "the newest ViceHook counts as new enough for 0.28.1 (1.3.3)" ($LASTEXITCODE -eq 0)
}

# 11. 1.3.5: the runners' layouts (from players' logs and the runners' own sources), found from runners.json; a runner's
#     own folder picked by hand means its mods folder (made if missing); VISE gets no second ViceHook.
function Put($p) { New-Item -ItemType Directory -Force -Path (Split-Path $p) | Out-Null; [IO.File]::WriteAllText($p, "x") }
$al = "$fake\Local\AmericasLauncher\sources\vodka\target\release"; Put "$al\vodka.exe"; New-Item -ItemType Directory -Force -Path "$al\mods" | Out-Null
$vl = "$drives\D\ViceLauncher\ports\vodka\app"; Put "$vl\vodka.exe"; New-Item -ItemType Directory -Force -Path "$vl\mods" | Out-Null
$fv = "$drives\F\VODKA"; Put "$fv\vodka.exe"; New-Item -ItemType Directory -Force -Path "$fv\mods" | Out-Null
$lmb = "$drives\D\GTA VI\LarpMoreBetter-0.8.0"; Put "$lmb\larp-launcher.exe"; Put "$lmb\bin\larp.exe"; Put "$lmb\lmb.toml"; New-Item -ItemType Directory -Force -Path "$lmb\mods" | Out-Null
$bog = "$fake\Local\VIctoryBogdy\launcher\versions\2.7.0"; Put "$bog\victory-amd.exe"; New-Item -ItemType Directory -Force -Path "$bog\mods" | Out-Null
$cl = "$drives\D\Games\Clancy"; Put "$cl\Clancy Launcher.exe"; Put "$cl\bin\clancy.exe"; New-Item -ItemType Directory -Force -Path "$cl\mods" | Out-Null
New-Item -ItemType Directory -Force -Path "$fake\Local\Kelvaroq\mods", "$fake\Local\VictoryX\mods" | Out-Null
Remove-Item -LiteralPath "$state\loaded.txt" -ErrorAction SilentlyContinue
$out = Run "install.bat /nopause" "q`r`n"
foreach ($c in @(@($al, "VODKA"), @($vl, "VODKA"), @($fv, "VODKA"), @($lmb, "larp-more-better"), @($bog, "victory-bogdy"), @($cl, "clancy-larp"))) {
  Check "found: $($c[0])\mods ($($c[1]))" (($out -match [regex]::Escape("$($c[0])\mods")) -and ($out -match [regex]::Escape("it's $($c[1])'s mods folder")))
}
Check "found: Kelvaroq's folder in AppData" ($out -match [regex]::Escape("$fake\Local\Kelvaroq\mods"))
Check "found: ReVive's folder in AppData" ($out -match [regex]::Escape("$fake\Local\VictoryX\mods"))
$fresh = "$drives\D\New Runner & Co\LarpMoreBetter-0.8.1"; Put "$fresh\larp-launcher.exe"; Put "$fresh\bin\larp.exe"; Put "$fresh\lmb.toml"
$out = Run "install.bat /fromsetup /nopause /mods `"$fresh`"" ""
Check "larp-more-better's own folder picked: its mods folder, made" (($out -match ("Your mods folder: " + [regex]::Escape("$fresh\mods"))) -and ((Text "$fresh\mods\OutfitBodyManager.asi") -eq "ours-menu"))
$vr = Join-Path $root "vise runner"; Put "$vr\bin\vise_core.dll"; Put "$vr\bin\larp.exe"; New-Item -ItemType Directory -Force -Path "$vr\mods" | Out-Null
$out = Run "install.bat /fromsetup /nopause /mods `"$vr\mods`"" "Y`r`n"
Check "VISE: it says VISE brings its own ViceHook" ($out -match "VISE is installed for this runner")
Check "VISE: no second ViceHook put in" (-not (Test-Path "$vr\mods\ViceHook.dll"))
Check "VISE: the menu went in" ((Text "$vr\mods\OutfitBodyManager.asi") -eq "ours-menu")

if ($fails) { Write-Host "$fails check(s) failed"; exit 1 }
Write-Host "all installer checks passed"
