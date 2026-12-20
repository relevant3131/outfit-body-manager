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

foreach ($f in "install.bat", "update.bat", "uninstall.bat", "update.cfg", "find_mods.ps1", "get_vicehook.ps1") { Copy-Item -LiteralPath "installer\$f" -Destination (Join-Path $tool $f) }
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
  $ErrorActionPreference = "Continue"  # a tool writing to stderr (curl's 404 when there's no release yet) isn't a test failure
  try { $out = ($keys | & cmd.exe /d /c $cmdline 2>&1 | Out-String) } finally { Pop-Location }
  Write-Host "----- $cmdline -----"; Write-Host $out
  return $out
}

# 1. No ViceHook anywhere: it says what's needed, offers to install it (declined here) and names where to get it, and
#    installs nothing.
$out = Run "install.bat /nopause" "N`r`n`r`n"
Check "without ViceHook: it says ViceHook is needed" ($out -match "ViceHook isn't installed")
Check "without ViceHook: it offers to install it" ($out -match "Download and install ViceHook now")
Check "without ViceHook: it names the download page" ($out -match "github.com/0x000NULL/vicehook/releases/latest")
Check "without ViceHook: nothing installed" (-not (Test-Path "$mods\OutfitBodyManager.asi"))

# 2. ViceHook in the mods folder, with this tool's old menu file, another mod, and a mod an earlier install moved to the
#    backup folder: the folder given as an argument.
[IO.File]::WriteAllText("$mods\ViceHook.dll", "vicehook")
[IO.File]::WriteAllText("$mods\OutfitManager.asi", "old-addon")
[IO.File]::WriteAllText("$mods\OtherMenu.asi", "other-mod")
New-Item -ItemType Directory -Force -Path $bk | Out-Null
[IO.File]::WriteAllText("$bk\MovedMenu.asi", "moved-mod")
$out = Run "install.bat `"$mods`"" "NN"
Check "install.bat finished" ($out -match "Done: installed into 1 mods folder")
Check "OutfitBodyManager.asi in the mods folder" ((Text "$mods\OutfitBodyManager.asi") -eq "ours-menu")
Check "this tool's old menu file replaced" (-not (Test-Path "$mods\OutfitManager.asi"))
Check "the other mod left where it is" ((Text "$mods\OtherMenu.asi") -eq "other-mod")
Check "the mod an earlier install moved out is back" (((Text "$mods\MovedMenu.asi") -eq "moved-mod") -and (-not (Test-Path "$bk\MovedMenu.asi")))
Check "ViceHook left alone" ((Text "$mods\ViceHook.dll") -eq "vicehook")
$installs = @((Text "$fake\Local\OutfitBodyManager\installs.txt") -split "`r?`n")
Check "installs.txt records the folder" ($installs -contains $mods)
$cfg = try { Text "$fake\Roaming\OutfitBodyManager\config.json" | ConvertFrom-Json } catch { $null }
Check "app config points at the game" ($cfg.game_folder -eq $mods)
Check "Start menu shortcut made" (Test-Path (Join-Path ([Environment]::GetFolderPath('Programs')) 'Outfit and Body Manager.lnk'))

# 2b. An old menu the running game still has open (it can be renamed, not overwritten): the new one still goes in.
[IO.File]::WriteAllText("$mods\OutfitBodyManager.asi", "old-menu-1.1.0")
$lock = [IO.File]::Open("$mods\OutfitBodyManager.asi", [IO.FileMode]::Open, [IO.FileAccess]::Read, ([IO.FileShare]::Read -bor [IO.FileShare]::Delete))
$out = Run "install.bat /fromsetup /nopause" ""
$lock.Close()
Check "a running game's old menu is replaced (moved aside)" ((Text "$mods\OutfitBodyManager.asi") -eq "ours-menu")
Check "it says the new menu loads next time" ($out -match "loads the next time you start the game")
$out = Run "install.bat /fromsetup /nopause" ""
Check "the old menu moved aside is cleared by the next install" (-not (Test-Path "$mods\OutfitBodyManager-old-*.bak"))
# 2c. A menu that can't be replaced at all is said plainly, never "installed".
$lock = [IO.File]::Open("$mods\OutfitBodyManager.asi", [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
[IO.File]::WriteAllText("$tool\OutfitBodyManager.asi", "ours-menu-2")
$out = Run "install.bat /fromsetup /nopause" ""
$lock.Close()
[IO.File]::WriteAllText("$tool\OutfitBodyManager.asi", "ours-menu")
Check "a menu that can't be replaced is reported" ($out -match "Couldn't put the new in-game menu")

# 3. Setup.exe's run: found from installs.txt, no questions.
$out = Run "install.bat /fromsetup /nopause" ""
Check "install.bat /fromsetup finished without the shortcut and open questions" (($out -match "Done: installed") -and ($out -notmatch "shortcut on your Desktop") -and ($out -notmatch "Open Outfit"))

# 4. update.bat repairs the menu and leaves the other mods.
Remove-Item -LiteralPath "$mods\OutfitBodyManager.asi"
$out = Run "update.bat" ""
if ($out -match "Couldn't reach GitHub" -or $out -match "had no release in it") {
  Write-Host "  (GitHub's API gave no release to the runner, so update.bat's repair step is run directly)"
  $out = Run "install.bat /update" ""
} else {
  Check "update.bat saw it is up to date" ($out -match "up to date")
}
Check "update repaired the mods folder" ((Text "$mods\OutfitBodyManager.asi") -eq "ours-menu")
Check "update left the other mods" (((Text "$mods\OtherMenu.asi") -eq "other-mod") -and ((Text "$mods\MovedMenu.asi") -eq "moved-mod"))

# 5. Uninstall.
$out = Run "uninstall.bat" "Y"
Check "uninstall removed OutfitBodyManager.asi" (-not (Test-Path "$mods\OutfitBodyManager.asi"))
Check "uninstall left ViceHook and the other mods" ((Test-Path "$mods\ViceHook.dll") -and (Test-Path "$mods\OtherMenu.asi"))

# 6. get_vicehook.ps1 for real: ViceHook's newest release downloaded, checked against its SHA-256 and installed by its
#    own installer into a mods folder given to it (LOCALAPPDATA and APPDATA still point into the test folder).
$vhMods = Join-Path $root "Vice (x86) & Hook\mods"
New-Item -ItemType Directory -Force -Path $vhMods | Out-Null
$vhOut = (& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $tool "get_vicehook.ps1") -ModsFolder $vhMods 2>&1 | Out-String)
Write-Host "----- get_vicehook.ps1 -----"; Write-Host $vhOut
if ($vhOut -match "Couldn't get ViceHook" -and $vhOut -match "(403|rate limit|Unable to connect|could not be resolved)") {
  Write-Host "  (GitHub refused the runner, so the ViceHook download isn't checked this run)"
} else {
  Check "get_vicehook.ps1 checked the download's SHA-256" ($vhOut -match "matches ViceHook's SHA-256")
  Check "get_vicehook.ps1 installed ViceHook into the mods folder" (Test-Path (Join-Path $vhMods "ViceHook.dll"))
  Check "ViceHook was installed with no menu of its own" (-not (Test-Path (Join-Path $vhMods "ViceMenu.asi")))
}

if ($fails) { Write-Host "$fails check(s) failed"; exit 1 }
Write-Host "all installer checks passed"
