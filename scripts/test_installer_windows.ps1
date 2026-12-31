<#
  Runs install.bat, update.bat and uninstall.bat for real on Windows (GitHub's windows runner), from a tool folder
  and a game folder whose names have "&" and "(x86)" in them, the paths that break batch files. LOCALAPPDATA and
  APPDATA point into the test folder, so nothing outside it is touched.

  1.1.3: the mods folder is the player's pick (Setup.exe's first page passes it as /mods, or it's asked for), and
  everything goes there only, never into a runner's folder that was only guessed.
#>
$ErrorActionPreference = "Stop"
$root = Join-Path $env:RUNNER_TEMP "solacevi test"
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
$tool = Join-Path $root "Tool & Stuff (x86)\SolaceVI"
$runner = Join-Path $root "Games (x86) & Co\release"
$mods = Join-Path $runner "mods"
$bk = Join-Path $runner "OutfitBodyManager-backup"
$fake = Join-Path $root "home"
$decoy = Join-Path $fake "Local\larp\mods"  # a runner's mods folder that isn't the one this player's runner loads
New-Item -ItemType Directory -Force -Path $tool, $mods, $decoy, "$fake\Local", "$fake\Roaming" | Out-Null
$env:LOCALAPPDATA = "$fake\Local"
$env:APPDATA = "$fake\Roaming"
$drives = Join-Path $root "drives"
$env:SVI_TEST_DRIVES = "$drives\D;$drives\F"  # stand-in drives for the search for runners (1.3.5), not the PC's own
New-Item -ItemType Directory -Force -Path "$drives\D", "$drives\F" | Out-Null
$state = "$fake\Local\SolaceVI"

foreach ($f in "install.bat", "update.bat", "uninstall.bat", "update.cfg", "choose_mods.ps1", "tidy_installs.ps1", "carry_over.ps1", "get_vicehook.ps1", "runners.json") { Copy-Item -LiteralPath "installer\$f" -Destination (Join-Path $tool $f) }
[IO.File]::WriteAllText("$tool\SolaceVI.asi", "ours-menu")
[IO.File]::WriteAllText("$tool\SolaceVI.exe", "not-really-an-exe")
$have = "0.0.0"
try { $have = ((Invoke-RestMethod -Headers @{ "User-Agent" = "solacevi-ci" } "https://api.github.com/repos/relevant3131/outfit-body-manager/releases/latest").tag_name) -replace '^v','' } catch { }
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
Check "nothing picked: no menu in the real folder" (-not (Test-Path "$mods\SolaceVI.asi"))
Check "nothing picked: no menu in the decoy folder" (-not (Test-Path "$decoy\SolaceVI.asi"))

# 2. A folder that can't be the mods folder (the tool's own) is refused; then the player stops.
$out = Run "install.bat /nopause /mods `"$tool`"" "q`r`n"
Check "the tool's own folder is refused" ($out -match "can't be your mods folder")
Check "refused: nothing installed there" (-not (Test-Path "$tool\SolaceVI\library"))

# 3. Setup.exe's run with the picked folder: there, and only there.
$out = Run "install.bat /fromsetup /nopause /mods `"$mods`"" ""
Check "install.bat finished" ($out -match "Done: installed into")
Check "SolaceVI.asi in the picked folder" ((Text "$mods\SolaceVI.asi") -eq "ours-menu")
Check "nothing in the decoy runner folder" (-not (Test-Path "$decoy\SolaceVI.asi"))
Check "the menu's own folder is made" (Test-Path "$mods\SolaceVI\library\outfits")
Check "this tool's old menu file replaced" (-not (Test-Path "$mods\OutfitManager.asi"))
Check "the other mod left where it is" ((Text "$mods\OtherMenu.asi") -eq "other-mod")
Check "the mod an earlier install moved out is back" (((Text "$mods\MovedMenu.asi") -eq "moved-mod") -and (-not (Test-Path "$bk\MovedMenu.asi")))
Check "ViceHook left alone" ((Text "$mods\ViceHook.dll") -eq "vicehook")
Check "an old ViceHook (no version) is offered an update (1.3.3)" ($out -match "Update ViceHook now")
$installs = @((Text "$state\installs.txt") -split "`r?`n" | Where-Object { $_ })
Check "installs.txt records the picked folder only" (($installs.Count -eq 1) -and ($installs[0] -eq $mods))
$cfg = try { Text "$fake\Roaming\SolaceVI\config.json" | ConvertFrom-Json } catch { $null }
Check "app config points at the picked folder" ($cfg.game_folder -eq $mods)
Check "a first install isn't told of another folder" ($out -notmatch "The menu is ")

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

# 5. 2.0.1: a player with a second runner (pasta: larp-more-better first, then Vodka Continued). The menu in the first one's
#    mods folder is no mistake: it stays, nothing is asked, and the saves there are in the new folder's library too.
Remove-Item -LiteralPath "$mods\SolaceVI.asi"
[IO.File]::WriteAllText("$decoy\SolaceVI.asi", "ours-menu-old")
New-Item -ItemType Directory -Force -Path "$decoy\SolaceVI\library\outfits" | Out-Null
[IO.File]::WriteAllText("$decoy\SolaceVI\library\outfits\Saved There.json", "{}")
[IO.File]::WriteAllLines("$state\installs.txt", [string[]]@($decoy))
$out = Run "install.bat /fromsetup /nopause /mods `"$mods`"" ""
Check "second runner: the menu is in the picked folder" ((Text "$mods\SolaceVI.asi") -eq "ours-menu")
Check "second runner: the first one keeps its menu" ((Text "$decoy\SolaceVI.asi") -eq "ours-menu-old")
Check "second runner: said so, not called a mistake, and not offered for removal" (($out -match "your other runner's mods folder too, and it stays there") -and ($out -notmatch "bug") -and ($out -notmatch "Take the menu out"))
Check "second runner: the save there came over" (Test-Path "$mods\SolaceVI\library\outfits\Saved There.json")
Check "second runner: the save there stays there too" (Test-Path "$decoy\SolaceVI\library\outfits\Saved There.json")
$installs = @((Text "$state\installs.txt") -split "`r?`n" | Where-Object { $_ })
Check "second runner: both folders are written down, the picked one first" (($installs.Count -eq 2) -and ($installs[0] -eq $mods) -and ($installs[1] -eq $decoy))
# a folder no runner loads (only tried): offered for removal, and taken out on their yes
$tried = Join-Path $root "Tried It & Co"; New-Item -ItemType Directory -Force -Path $tried | Out-Null
[IO.File]::WriteAllText("$tried\SolaceVI.asi", "ours-menu-old")
Remove-Item -LiteralPath "$decoy\SolaceVI.asi"
[IO.File]::WriteAllLines("$state\installs.txt", [string[]]@($tried))
$out = Run "install.bat /fromsetup /nopause /mods `"$mods`"" "Y`r`n"
Check "a folder no runner loads: offered, and taken out on a yes" (($out -match "no runner I know loads mods from it") -and -not (Test-Path "$tried\SolaceVI.asi"))
$installs = @((Text "$state\installs.txt") -split "`r?`n" | Where-Object { $_ })
Check "then updates go to the picked folder only" (($installs.Count -eq 1) -and ($installs[0] -eq $mods))

# 6. An old menu the running game still has open (it can be renamed, not overwritten): the new one still goes in.
[IO.File]::WriteAllText("$mods\SolaceVI.asi", "old-menu-1.1.0")
$lock = [IO.File]::Open("$mods\SolaceVI.asi", [IO.FileMode]::Open, [IO.FileAccess]::Read, ([IO.FileShare]::Read -bor [IO.FileShare]::Delete))
$out = Run "install.bat /fromsetup /nopause /mods `"$mods`"" ""
$lock.Close()
Check "a running game's old menu is replaced (moved aside)" ((Text "$mods\SolaceVI.asi") -eq "ours-menu")
Check "it says the new menu loads next time" ($out -match "loads the next time you start the game")
$out = Run "install.bat /fromsetup /nopause /mods `"$mods`"" ""
Check "the old menu moved aside is cleared by the next install" (-not (Test-Path "$mods\SolaceVI-old-*.bak"))
$lock = [IO.File]::Open("$mods\SolaceVI.asi", [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
[IO.File]::WriteAllText("$tool\SolaceVI.asi", "ours-menu-2")
$out = Run "install.bat /fromsetup /nopause /mods `"$mods`"" ""
$lock.Close()
[IO.File]::WriteAllText("$tool\SolaceVI.asi", "ours-menu")
Check "a menu that can't be replaced is reported" ($out -match "Couldn't put the new in-game menu")

# 7. A folder typed at the question (no /mods).
$out = Run "install.bat /fromsetup /nopause" "$mods`r`n"
Check "a pasted folder is used" (($out -match "Installing into: ") -and ($out -match "Done: installed"))

# 8. update.bat: the folder the game loaded the menu from, no questions, and the other mods left.
[IO.File]::WriteAllText("$state\loaded.txt", "$mods\SolaceVI.asi|1.1.2`r`n")
Remove-Item -LiteralPath "$mods\SolaceVI.asi"
$out = Run "update.bat" ""
if ($out -match "Couldn't reach GitHub" -or $out -match "had no release in it") {
  Write-Host "  (GitHub's API gave no release to the runner, so update.bat's repair step is run directly)"
  $out = Run "install.bat /update" ""
}
Check "update repaired the loaded folder" ((Text "$mods\SolaceVI.asi") -eq "ours-menu")
Check "update asked nothing" ($out -notmatch "Type a number")
Check "update left the other mods" (((Text "$mods\OtherMenu.asi") -eq "other-mod") -and ((Text "$mods\MovedMenu.asi") -eq "moved-mod"))
Check "update put nothing in the decoy folder" (-not (Test-Path "$decoy\SolaceVI.asi"))

# 8b. 2.0.0: update.bat's own decision, taken from the file and asked with GitHub answers of ours: a beta gets the release it leads up
#     to and what comes after, never an older one; everyone else gets any other version, as before, but none from before the mod's new name (no files of that name in it).
$bat = [IO.File]::ReadAllText("$tool\update.bat")
$decide = [regex]::Match($bat, '(?m)-Command "(\$r=Get-Content.*?)"`\)').Groups[1].Value
Check "update.bat's decision can be read" ($decide -match "REL_VER=")
$env:WORK = Join-Path $root "decide"
New-Item -ItemType Directory -Force -Path $env:WORK | Out-Null
foreach ($c in @(@("1.4.3", "v2.0.0", "NEWER=1"), @("1.4.3", "v1.4.3", ""), @("2.0.0 beta 1", "v2.0.0", "NEWER=1"), @("2.0.0 beta 1", "v2.0.1", "NEWER=1"),
                 @("2.0.0 beta 1", "v1.4.3", "AHEAD=1"), @("2.0.0", "v2.0.0", ""), @("1.9.0", "v2.0.0", "NEWER=1"), @("2.0.0", "v1.4.3", "AHEAD=1"))) {
  [IO.File]::WriteAllText("$env:WORK\release.json", '{"tag_name":"' + $c[1] + '","assets":[]}')
  $env:HAVE = $c[0]
  $said = (& powershell -NoProfile -NonInteractive -Command $decide | Where-Object { $_ -match "^(NEWER|AHEAD)=" }) -join ","
  Check "on $($c[0]) with $($c[1]) out: $(if ($c[2]) { $c[2] } else { 'nothing' })" ($said -eq $c[2])
}
Remove-Item Env:HAVE, Env:WORK
[IO.File]::WriteAllText("$tool\version.txt", "99.0.0 beta 1")
$out = Run "update.bat" ""
if ($out -notmatch "Couldn't reach GitHub" -and $out -notmatch "had no release in it") {
  Check "a beta ahead of the newest release keeps its files and says so" (($out -match "ahead of the newest release") -and ((Text "$mods\SolaceVI.asi") -eq "ours-menu"))
}
[IO.File]::WriteAllText("$tool\version.txt", $have)

# 9. Uninstall.
$out = Run "uninstall.bat" "Y"
Check "uninstall removed SolaceVI.asi" (-not (Test-Path "$mods\SolaceVI.asi"))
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
# 2.0.1: Vodka Continued (pasta): in its usual folder with no mods folder yet, it's offered, and made when it's picked
$vc = "$fake\Local\vodka-continued"; Put "$vc\vodka-continued.exe"; Put "$vc\vodka-continued-launcher.exe"
$out = Run "install.bat /nopause" "q`r`n"
Check "Vodka Continued with no mods folder: offered" (($out -match [regex]::Escape("$vc\mods")) -and ($out -match "Vodka Continued loads mods from here") -and -not (Test-Path "$vc\mods"))
$n = if ($out -match "(\d+)\. [^\r\n]*vodka-continued\\mods") { $Matches[1] } else { "q" }
$out = Run "install.bat /fromsetup /nopause" "$n`r`nN`r`nN`r`nN`r`n"  # (/fromsetup: no question about a shortcut)
Check "Vodka Continued: its number picked: the folder is made and the menu goes in" ((Text "$vc\mods\SolaceVI.asi") -eq "ours-menu")
$vo = "$drives\F\Launchers (x86)\vodka-continued-win64"; Put "$vo\vodka-continued.exe"; New-Item -ItemType Directory -Force -Path "$vo\mods" | Out-Null
$out = Run "install.bat /nopause" "q`r`n"
Check "Vodka Continued: both of its mods folders are found" (($out -match [regex]::Escape("$vo\mods")) -and ($out -match [regex]::Escape("$vc\mods")) -and ($out -match [regex]::Escape("it's Vodka Continued's mods folder")))
Check "and no new one is offered then" ($out -notmatch "no mods folder yet")
$out = Run "install.bat /fromsetup /nopause /mods `"$vo\mods`"" "N`r`n"
Check "a second runner beside it: the first one's menu stays, no word of a mistake" ((Text "$vc\mods\SolaceVI.asi") -eq "ours-menu" -and ($out -notmatch "bug") -and ($out -notmatch "Take the menu out"))
$fresh = "$drives\D\New Runner & Co\LarpMoreBetter-0.8.1"; Put "$fresh\larp-launcher.exe"; Put "$fresh\bin\larp.exe"; Put "$fresh\lmb.toml"
$out = Run "install.bat /fromsetup /nopause /mods `"$fresh`"" ""
Check "larp-more-better's own folder picked: its mods folder, made" (($out -match ("Your mods folder: " + [regex]::Escape("$fresh\mods"))) -and ((Text "$fresh\mods\SolaceVI.asi") -eq "ours-menu"))
$vr = Join-Path $root "vise runner"; Put "$vr\bin\vise_core.dll"; Put "$vr\bin\ViceHook.dll"; Put "$vr\bin\larp.exe"; New-Item -ItemType Directory -Force -Path "$vr\mods" | Out-Null
$out = Run "install.bat /fromsetup /nopause /mods `"$vr\mods`"" "Y`r`n"
Check "VISE: it says VISE brings its own ViceHook" ($out -match "VISE is installed for this runner")
Check "VISE: no second ViceHook put in" (-not (Test-Path "$vr\mods\ViceHook.dll"))
Check "VISE: the menu went in" ((Text "$vr\mods\SolaceVI.asi") -eq "ours-menu")

# 12. 1.4.4: VISE beside the runner's program, the mods folder somewhere else (Vodka's in AppData): VISE's ViceHook is
#     the one, so ours isn't offered; another ViceHook.dll is only set aside (renamed) on a yes; the menu goes where VISE
#     loads it from. None of it without VISE.
$vm = "$fake\Local\VODKA\mods"; New-Item -ItemType Directory -Force -Path $vm | Out-Null
[IO.File]::WriteAllText("$vm\OtherMenu.asi", "other-mod")
$vv = "$drives\V\GAMES\Grand Theft Auto VI (x86) & Co\_vodka-win64"
foreach ($f in "vodka.exe", "vise_core.dll", "plugins\vise-menu.asi") { Put "$vv\$f" }
[IO.File]::WriteAllText("$vv\ViceHook.dll", "vise-bridge")
$lc = "$fake\Roaming\app.skuza.vodka\launcher-config.json"
function Launcher($exe) { New-Item -ItemType Directory -Force -Path (Split-Path $lc) | Out-Null; [IO.File]::WriteAllText($lc, (@{ paths = @{ larpExe = $exe } } | ConvertTo-Json)) }
function Vodka($keys) { return (Run "install.bat /fromsetup /nopause /mods `"$vm`"" $keys) }

# VISE beside the program Vodka's launcher starts
Launcher "$vv\vodka.exe"
$out = Vodka "Y`r`n"
Check "Vodka with VISE: VISE is noticed beside vodka.exe" (($out -match "VISE is installed for this runner") -and ($out -match [regex]::Escape($vv)))
Check "Vodka with VISE: no second ViceHook offered or put in" (($out -notmatch "ViceHook isn't in that folder") -and -not (Test-Path "$vm\ViceHook.dll"))
Check "Vodka with VISE: the menu went into the mods folder" ((Text "$vm\SolaceVI.asi") -eq "ours-menu")
Check "Vodka with VISE: the app is told where the ViceHook is" ((Text "$state\vise.txt") -eq "$vm|$vv")

# a second ViceHook.dll already there: asked; left on a no, renamed on a yes, never deleted
[IO.File]::WriteAllText("$vm\ViceHook.dll", "players-own")
$out = Vodka "N`r`n"
Check "a second ViceHook: the installer asks" (($out -match "You also have the real ViceHook, in") -and ($out -match "Does your game crash as it starts\?"))
Check "a second ViceHook: a no leaves it" (((Text "$vm\ViceHook.dll") -eq "players-own") -and -not (Test-Path "$vm\*.off"))
$out = Vodka ""
Check "a second ViceHook: no answer leaves it" ((Text "$vm\ViceHook.dll") -eq "players-own")
$out = Vodka "Y`r`n"
Check "a second ViceHook: a yes sets it aside, whole" (-not (Test-Path "$vm\ViceHook.dll") -and ((Text "$vm\ViceHook.dll.off") -eq "players-own"))
[IO.File]::WriteAllText("$vm\ViceHook.dll", "players-newer")
$out = Vodka "Y`r`n"
Check "a second ViceHook: one set aside before isn't lost" (((Text "$vm\ViceHook.dll.off") -eq "players-own") -and (@(Get-ChildItem "$vm\*.off" | Where-Object { (Text $_.FullName) -eq "players-newer" }).Count -eq 1))
Check "a second ViceHook: VISE's own and the other mods are left" (((Text "$vv\ViceHook.dll") -eq "vise-bridge") -and ((Text "$vm\OtherMenu.asi") -eq "other-mod") -and (Test-Path "$vv\plugins\vise-menu.asi"))

# an update of a menu the game loaded from there
[IO.File]::WriteAllText("$state\loaded.txt", "$vm\SolaceVI.asi|1.4.3`r`n")
$out = Run "install.bat /update" ""
Check "an update with VISE: no ViceHook offered" (($out -match "VISE is installed for this runner") -and ($out -notmatch "ViceHook isn't in that folder|Update ViceHook") -and -not (Test-Path "$vm\ViceHook.dll"))
Remove-Item -LiteralPath "$state\loaded.txt"

# VISE's own plugins folder has the menu (VISE's installer moves it there): that copy is the one replaced
[IO.File]::WriteAllText("$vv\plugins\SolaceVI.asi", "old-menu")
[IO.File]::WriteAllText("$vm\SolaceVI.asi", "older-menu")
$out = Vodka ""
Check "the menu in VISE's plugins: it's replaced there" (($out -match "VISE loads the menu from its plugins folder") -and ((Text "$vv\plugins\SolaceVI.asi") -eq "ours-menu"))
Check "the menu in VISE's plugins: no ViceHook put in either folder" (-not (Test-Path "$vv\plugins\ViceHook.dll") -and -not (Test-Path "$vm\ViceHook.dll"))
Check "the menu in VISE's plugins: the other copy isn't taken out without a yes" ((Text "$vm\SolaceVI.asi") -eq "older-menu")
$cfg = try { Text "$fake\Roaming\SolaceVI\config.json" | ConvertFrom-Json } catch { $null }
Check "the menu in VISE's plugins: the app points there" ($cfg.game_folder -eq "$vv\plugins")
# VISE's ViceHook can be in that folder itself: it's VISE's, not a second one
Remove-Item -LiteralPath "$vv\ViceHook.dll"; [IO.File]::WriteAllText("$vv\plugins\ViceHook.dll", "vise-bridge")
$out = Vodka "Y`r`nY`r`n"
Check "VISE's ViceHook in its plugins folder is left alone" (($out -notmatch "another ViceHook\.dll in") -and ((Text "$vv\plugins\ViceHook.dll") -eq "vise-bridge"))
Remove-Item -LiteralPath "$vv\plugins\ViceHook.dll", "$vv\plugins\SolaceVI.asi"; [IO.File]::WriteAllText("$vv\ViceHook.dll", "vise-bridge")

# no launcher to say which: copies of Vodka with and without VISE are on this PC, so it's asked
Remove-Item -LiteralPath $lc
$env:SVI_TEST_DRIVES = "$drives\V;$drives\F"
$out = Vodka "Y`r`n"
Check "Vodka with and without VISE: it asks which" (($out -match "is on your PC without VISE too") -and ($out -match [regex]::Escape($fv)))
Check "Vodka with and without VISE: yes means VISE's ViceHook" (($out -match "VISE is installed for this runner") -and ($out -notmatch "ViceHook isn't in that folder"))
$out = Vodka "N`r`n"
Check "Vodka with and without VISE: no means ViceHook is offered" (($out -notmatch "VISE is installed for this runner") -and ($out -match "ViceHook isn't in that folder"))
# only the one with VISE on this PC: found with no question
$env:SVI_TEST_DRIVES = "$drives\V"
Remove-Item -LiteralPath "$al\vodka.exe"
$out = Vodka ""
Check "VISE found beside a Vodka that no launcher names" (($out -match "VISE is installed for this runner") -and ($out -notmatch "without VISE too"))

# no VISE, or one with no ViceHook of its own: ViceHook is offered as before, and one that's there is left
Remove-Item -LiteralPath "$vv\ViceHook.dll"
$out = Vodka ""
Check "a VISE with no ViceHook: ours is offered" (($out -match "ViceHook isn't in that folder") -and ($out -notmatch "VISE is installed for this runner"))
Remove-Item -LiteralPath "$vv\vise_core.dll"; Launcher "$vv\vodka.exe"
$out = Vodka ""
Check "no VISE: ViceHook is offered" (($out -match "ViceHook isn't in that folder") -and ($out -notmatch "VISE is installed for this runner"))
Check "no VISE: the app isn't told of one" (-not (Test-Path "$state\vise.txt"))
Copy-Item -LiteralPath $sysDll -Destination "$vm\ViceHook.dll"
$out = Vodka "Y`r`n"
Check "no VISE: the ViceHook there stays, with no question" (($out -notmatch "another ViceHook\.dll in") -and ((Get-Item "$vm\ViceHook.dll").Length -eq (Get-Item $sysDll).Length))

# 13. 2.0.0: from a version with the mod's old name (OutfitBodyManager): its update.bat has put the new files beside the old ones in the
#     tool's folder and runs install.bat /update.
$om = Join-Path $root "Old (x86) & Name\mods"; New-Item -ItemType Directory -Force -Path "$om\OutfitBodyManager\library\outfits" | Out-Null
Copy-Item -LiteralPath $sysDll -Destination "$om\ViceHook.dll"
[IO.File]::WriteAllText("$om\OtherMenu.asi", "other-mod")
[IO.File]::WriteAllText("$om\OutfitBodyManager.asi", "menu-1.4.3")
[IO.File]::WriteAllText("$om\OutfitBodyManager\library\outfits\beach.json", "beach")
$sun = [string][char]0x2600
[IO.File]::WriteAllText("$om\OutfitBodyManager\library\outfits\sun $sun.json", "sun")
[IO.File]::WriteAllText("$om\OutfitBodyManager\settings.ini", "menu_side=1")
[IO.File]::WriteAllText("$om\OutfitBodyManager\two_looks.json", "{}")
$os = "$fake\Local\OutfitBodyManager"; $oc = "$fake\Roaming\OutfitBodyManager"
Remove-Item -Recurse -Force -LiteralPath $state, "$fake\Roaming\SolaceVI"
New-Item -ItemType Directory -Force -Path $os, $oc | Out-Null
[IO.File]::WriteAllText("$os\loaded.txt", "$om\OutfitBodyManager.asi|1.4.3`r`n")
[IO.File]::WriteAllText("$os\installs.txt", "$om`r`n")
[IO.File]::WriteAllText("$oc\config.json", '{"tutorial_seen": true, "game_folder": "x"}')
foreach ($e in "exe", "asi") { [IO.File]::WriteAllText("$tool\OutfitBodyManager.$e", "old") }
$lock = [IO.File]::Open("$om\OutfitBodyManager.asi", [IO.FileMode]::Open, [IO.FileAccess]::Read, ([IO.FileShare]::Read -bor [IO.FileShare]::Delete))  # the game runs
$out = Run "install.bat /update" ""
$lock.Close()
Check "old name: the new menu is in the folder the game loaded the old one from" ((Text "$om\SolaceVI.asi") -eq "ours-menu")
Check "old name: the old menu can't load any more, also with the game running" (-not (Test-Path "$om\OutfitBodyManager.asi") -and (@(Get-ChildItem $om -Filter *.asi).Count -eq 2))
Check "old name: the saves and settings came over" (((Text "$om\SolaceVI\library\outfits\beach.json") -eq "beach") -and ((Text "$om\SolaceVI\library\outfits\sun $sun.json") -eq "sun") -and ((Text "$om\SolaceVI\settings.ini") -eq "menu_side=1") -and (Test-Path "$om\SolaceVI\two_looks.json"))
Check "old name: the old folder is still there, whole" (((Text "$om\OutfitBodyManager\library\outfits\beach.json") -eq "beach") -and ((Text "$om\OutfitBodyManager\settings.ini") -eq "menu_side=1"))
$cfg = try { Text "$fake\Roaming\SolaceVI\config.json" | ConvertFrom-Json } catch { $null }
Check "old name: the app's settings came over, and it points at the folder" (($cfg.tutorial_seen -eq $true) -and ($cfg.game_folder -eq $om))
Check "old name: the tool's old app and menu files are gone" (-not (Test-Path "$tool\OutfitBodyManager.*"))
Remove-Item -LiteralPath "$om\SolaceVI\library\outfits\beach.json"; [IO.File]::WriteAllText("$om\SolaceVI\settings.ini", "menu_side=0")
[IO.File]::WriteAllText("$om\OutfitBodyManager\library\outfits\later.json", "later")
$out = Run "install.bat /update" ""
Check "old name, again: a save deleted since stays deleted, a changed setting stays, a save made since comes over" (-not (Test-Path "$om\SolaceVI\library\outfits\beach.json") -and ((Text "$om\SolaceVI\settings.ini") -eq "menu_side=0") -and ((Text "$om\SolaceVI\library\outfits\later.json") -eq "later"))
Check "old name, again: the file set aside is cleared, and nothing is there twice" (-not (Test-Path "$om\*.bak") -and (@(Get-ChildItem "$om\SolaceVI\library\outfits" | Where-Object { $_.Name -match "^(beach|sun|later)" }).Count -eq 2))
# the menu, the app and the installer read each other's list of what's been brought
$py = (Get-Command python -ErrorAction SilentlyContinue).Source
if ($py) {
  Push-Location app; $n = (& $py -c "import carry,sys; print(carry.folder(sys.argv[1], sys.argv[2]))" "$om\OutfitBodyManager" "$om\SolaceVI" | Out-String).Trim(); Pop-Location
  Check "old name: the app finds nothing left to bring after the installer" ($n -eq "(0, 0)")
}
# VISE's plugins folder has the old menu
Put "$vv\vise_core.dll"; [IO.File]::WriteAllText("$vv\ViceHook.dll", "vise-bridge"); Launcher "$vv\vodka.exe"
[IO.File]::WriteAllText("$vv\plugins\OutfitBodyManager.asi", "menu-1.4.3"); New-Item -ItemType Directory -Force -Path "$vv\plugins\OutfitBodyManager\library\both" | Out-Null
[IO.File]::WriteAllText("$vv\plugins\OutfitBodyManager\library\both\me.json", "me")
$out = Vodka "N`r`n"
Check "old name in VISE's plugins: the new menu goes there, with the saves, and the old one is out" (((Text "$vv\plugins\SolaceVI.asi") -eq "ours-menu") -and ((Text "$vv\plugins\SolaceVI\library\both\me.json") -eq "me") -and -not (Test-Path "$vv\plugins\OutfitBodyManager.asi"))
# uninstall: both names, everywhere either was installed
[IO.File]::WriteAllText("$state\installs.txt", "$om`r`n"); [IO.File]::WriteAllText("$om\OutfitBodyManager.asi", "back again")
$out = Run "uninstall.bat" "Y"
Check "old name: uninstall takes out both" (-not (Test-Path "$om\SolaceVI.asi") -and -not (Test-Path "$om\OutfitBodyManager.asi") -and (Test-Path "$om\OtherMenu.asi"))
Check "old name: uninstall keeps the saves" ((Test-Path "$om\SolaceVI\library\outfits\later.json") -and (Test-Path "$om\OutfitBodyManager\library\outfits\beach.json"))

if ($fails) { Write-Host "$fails check(s) failed"; exit 1 }
Write-Host "all installer checks passed"
