<#
  2.0.0: from a version with the mod's old name to this build, for real (GitHub's windows runner, after build_release.ps1). Nothing is stood
  in for but GitHub's answer: a small server on this PC gives the release as GitHub would, with this build's own files.

   1. 1.4.3 as a player has it (its portable zip from its release page), its own update.bat run as a player runs it, then the new one's.
   2. the same from the newest test build before the new name, when this run may see it.
   3. 1.4.3's own Setup.exe, then this build's over it, then uninstalled.

  1 and 2 run with LOCALAPPDATA and APPDATA in the test folder. 3 uses the runner's own, as Setup.exe asks Windows where they are.
#>
param([string]$Beta = "test-friend-2.0.0-beta33")
$ErrorActionPreference = "Stop"
$repo = if ($env:GITHUB_REPOSITORY) { $env:GITHUB_REPOSITORY } else { "relevant3131/outfit-body-manager" }
$version = (Get-Content VERSION -TotalCount 1).Trim(); $shown = $version -replace '-beta\.', ' beta '
$work = Join-Path $env:RUNNER_TEMP "old name"
if (Test-Path $work) { Remove-Item -Recurse -Force $work }
$www = Join-Path $work "www"
New-Item -ItemType Directory -Force -Path $www | Out-Null
$fails = 0
function Check($what, $ok) { if ($ok) { Write-Host "  ok    $what" } else { Write-Host "  FAIL  $what"; $script:fails++ } }
function Text($p) { if (Test-Path -LiteralPath $p) { [IO.File]::ReadAllText($p) } else { $null } }
function Hash($p) { if (Test-Path -LiteralPath $p) { (Get-FileHash -LiteralPath $p).Hash } else { "none" } }

# the release as GitHub gives it, with every file build_release.ps1 made for it
$files = @(Get-ChildItem dist -File) + @(Get-ChildItem dist/for-older-versions -File)
$files | ForEach-Object { Copy-Item $_.FullName $www }
$port = 8123
@{ tag_name = "v" + ($version -split '-')[0]; draft = $false; prerelease = $false; html_url = "https://github.com/$repo/releases/tag/x"; body = "x"
   assets = @($files | ForEach-Object { @{ name = $_.Name; browser_download_url = "http://127.0.0.1:$port/$($_.Name)" } }) } | ConvertTo-Json -Depth 5 | Set-Content -Encoding ascii "$www\latest.json"
$server = Start-Process python -ArgumentList "-m", "http.server", "$port", "--bind", "127.0.0.1", "--directory", "`"$www`"" -PassThru -WindowStyle Hidden
Start-Sleep -Seconds 3
$newAsi = Hash "dist\SolaceVI\SolaceVI.asi"
$realLocal = $env:LOCALAPPDATA; $realRoaming = $env:APPDATA

function RunUpdate($tool) {
  $bat = Join-Path $tool "update.bat"
  $t = [IO.File]::ReadAllText($bat); $asks = "https://api.github.com/repos/%REPO%/releases/latest"
  if (-not $t.Contains($asks)) { throw "update.bat doesn't ask where it did" }
  [IO.File]::WriteAllText($bat, $t.Replace($asks, "http://127.0.0.1:$port/latest.json"))
  Push-Location $tool; $ErrorActionPreference = "Continue"
  try { $out = ("`r`n`r`n`r`n" | & cmd.exe /d /c "update.bat" 2>&1 | Out-String) } finally { Pop-Location; $ErrorActionPreference = "Stop" }
  Write-Host "----- update.bat -----"; Write-Host $out
  return $out
}
function FromZip($name, $zip) {
  Write-Host ""; Write-Host "==== from $name to $shown ===="
  $root = Join-Path $work "from $name & co (x86)"; $fake = Join-Path $root "home"; $mods = Join-Path $root "Games (x86)\vodka\target\release\mods"
  $tool = Join-Path $fake "Local\Programs\OutfitBodyManager"; $os = "$fake\Local\OutfitBodyManager"; $oc = "$fake\Roaming\OutfitBodyManager"
  New-Item -ItemType Directory -Force -Path $tool, $os, $oc, "$mods\OutfitBodyManager\library\outfits", "$mods\OutfitBodyManager\library\both" | Out-Null
  $env:LOCALAPPDATA = "$fake\Local"; $env:APPDATA = "$fake\Roaming"
  Expand-Archive -LiteralPath $zip -DestinationPath (Join-Path $root "zip") -Force
  $old = (Get-ChildItem -LiteralPath (Join-Path $root "zip") -Directory | Where-Object { Test-Path (Join-Path $_.FullName "install.bat") } | Select-Object -First 1).FullName
  Copy-Item -Recurse -Force (Join-Path $old "*") $tool
  Copy-Item (Join-Path $old "vicehook\ViceHook.dll") "$mods\ViceHook.dll"
  Copy-Item (Join-Path $old "OutfitBodyManager.asi") "$mods\OutfitBodyManager.asi"
  [IO.File]::WriteAllText("$mods\OtherMod.asi", "other-mod")
  [IO.File]::WriteAllText("$mods\OutfitBodyManager\library\outfits\mine.json", '{"type":"outfit","format":1,"name":"Mine","who":"lucia","outfit":"12510F45","created":1}')
  [IO.File]::WriteAllText("$mods\OutfitBodyManager\library\both\me.json", '{"type":"both","format":1,"name":"Me","who":"lucia","outfit":"12510F45","shape":{"size":100},"created":1}')
  [IO.File]::WriteAllText("$mods\OutfitBodyManager\settings.ini", "menu_side=1`n")
  [IO.File]::WriteAllText("$os\loaded.txt", "$mods\OutfitBodyManager.asi|$name`r`n"); [IO.File]::WriteAllText("$os\installs.txt", "$mods`r`n")
  [IO.File]::WriteAllText("$oc\config.json", ('{"tutorial_seen": true, "update_check": false, "game_folder": ' + ($mods | ConvertTo-Json) + '}'))
  Check "$name is what's there before" ((Text "$tool\version.txt").Trim() -eq $name)
  $out = RunUpdate $tool
  Check "its own update.bat finds the new version, checks it and takes it" (($out -match "is out\. Downloading") -and ($out -match "matches the release's SHA-256") -and ((Text "$tool\version.txt").Trim() -eq $shown))
  Check "the new menu is in the mods folder" ((Hash "$mods\SolaceVI.asi") -eq $newAsi)
  Check "the old menu isn't: one menu, and the other mod" ((@(Get-ChildItem -LiteralPath $mods -Filter *.asi | ForEach-Object Name | Sort-Object) -join ",") -eq "OtherMod.asi,SolaceVI.asi")
  Check "saves and settings came over" ((Test-Path "$mods\SolaceVI\library\outfits\mine.json") -and (Test-Path "$mods\SolaceVI\library\both\me.json") -and ((Text "$mods\SolaceVI\settings.ini") -eq "menu_side=1`n"))
  Check "and are still in the old folder" ((Test-Path "$mods\OutfitBodyManager\library\outfits\mine.json") -and (Test-Path "$mods\OutfitBodyManager\settings.ini"))
  Check "the new app is there, the old one isn't" ((Test-Path "$tool\SolaceVI.exe") -and -not (Test-Path "$tool\OutfitBodyManager.exe") -and -not (Test-Path "$tool\OutfitBodyManager.asi"))
  $cfg = Text "$fake\Roaming\SolaceVI\config.json" | ConvertFrom-Json
  Check "the app's settings came over" (($cfg.tutorial_seen -eq $true) -and ($cfg.game_folder -eq $mods))
  $p = Start-Process -FilePath "$tool\SolaceVI.exe" -WorkingDirectory $tool -PassThru
  Start-Sleep -Seconds 10
  Check "the app starts and stays open" (-not $p.HasExited)
  if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; Start-Sleep -Seconds 2 }
  # and from here on: the new update.bat with the files by their new name
  Remove-Item -LiteralPath "$mods\SolaceVI\library\outfits\mine.json"
  $out = RunUpdate $tool
  Check "the new update.bat finds the download by its new name" ($(if ($version -match 'beta') { $out -match "matches the release's SHA-256" } else { $out -match "up to date" }) -and ((Hash "$mods\SolaceVI.asi") -eq $newAsi))
  Check "a save deleted since stays deleted" (-not (Test-Path "$mods\SolaceVI\library\outfits\mine.json") -and (Test-Path "$mods\SolaceVI\library\both\me.json"))
}

$z = Join-Path $work "143"
gh release download v1.4.3 --repo $repo --dir $z --pattern "*-portable.zip" --pattern "*-Setup.exe"
if ($LASTEXITCODE) { throw "1.4.3 didn't download" }
FromZip "1.4.3" (Get-ChildItem $z -Filter *.zip).FullName
$b = Join-Path $work "beta"
gh release download $Beta --repo $repo --dir $b --pattern "OutfitBodyManager-*-portable.zip" 2>$null
if ($LASTEXITCODE) { Write-Host "  (the test build $Beta can't be seen from this run: only 1.4.3 is checked)" }
else { $bz = (Get-ChildItem $b -Filter *.zip | Select-Object -First 1); FromZip (($bz.Name -replace '^OutfitBodyManager-|-portable\.zip$', '') -replace '-beta\.', ' beta ') $bz.FullName }
$global:LASTEXITCODE = 0

Write-Host ""; Write-Host "==== 1.4.3's Setup.exe, then this one over it ===="
$env:LOCALAPPDATA = $realLocal; $env:APPDATA = $realRoaming
$mods = "$realLocal\victory\mods"; $programs = "$realLocal\Programs"; $menu = [Environment]::GetFolderPath('Programs')
New-Item -ItemType Directory -Force -Path "$mods\OutfitBodyManager\library\outfits" | Out-Null
Copy-Item (Join-Path $env:WINDIR "System32\version.dll") "$mods\ViceHook.dll"  # one with a version new enough: no question about it
[IO.File]::WriteAllText("$mods\OutfitBodyManager\library\outfits\mine.json", "{}")
function Entries { return @(Get-ChildItem "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall" -ErrorAction SilentlyContinue | ForEach-Object { Get-ItemProperty $_.PSPath } | Where-Object { $_.DisplayName -match "SolaceVI|Outfit" }) }
# With nobody at the keyboard its last "press any key" waits: that window is closed once it has been open for a while.
function Quietly($exe, $a, $bat, $secs) {
  $p = Start-Process -FilePath $exe -ArgumentList $a -PassThru
  $end = (Get-Date).AddSeconds(240)
  while (-not $p.HasExited -and (Get-Date) -lt $end) {
    Start-Sleep -Seconds 2
    Get-CimInstance Win32_Process -Filter "Name='cmd.exe'" | Where-Object { $_.CommandLine -like "*$bat*" -and $_.CreationDate -lt (Get-Date).AddSeconds(-$secs) } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
  }
  if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; Write-Host "  $exe didn't end" }
  Start-Sleep -Seconds 3
}
Quietly (Get-ChildItem $z -Filter *.exe).FullName @("/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/TASKS=desktopicon") "install.bat" 60
Check "1.4.3 is installed by its own Setup.exe" ((Test-Path "$programs\OutfitBodyManager\OutfitBodyManager.exe") -and (Test-Path "$mods\OutfitBodyManager.asi") -and (Entries).Count -eq 1)
Quietly (Get-ChildItem dist -Filter "SolaceVI-*-Setup.exe").FullName @("/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/TASKS=desktopicon", "/LOG=`"$work\setup.log`"") "install.bat" 60
$e = @(Entries); $e | ForEach-Object { Write-Host "  in Windows' list: $($_.DisplayName) $($_.DisplayVersion), in $($_.InstallLocation)" }
Check "Windows' list has one entry, SolaceVI" (($e.Count -eq 1) -and ($e[0].DisplayName -eq "SolaceVI") -and ($e[0].InstallLocation -like "*\Programs\SolaceVI*"))
Check "the app is in its new folder" (Test-Path "$programs\SolaceVI\SolaceVI.exe")
Check "the old program folder is gone" (-not (Test-Path "$programs\OutfitBodyManager"))
if (Test-Path "$programs\OutfitBodyManager") { Get-ChildItem -Recurse "$programs\OutfitBodyManager" | Select-Object -First 20 | ForEach-Object { Write-Host "    left: $($_.FullName)" } }
Check "the mods folder has the new menu and not the old one" (((Hash "$mods\SolaceVI.asi") -eq $newAsi) -and -not (Test-Path "$mods\OutfitBodyManager.asi"))
Check "the save came over, and is still in the old folder" ((Test-Path "$mods\SolaceVI\library\outfits\mine.json") -and (Test-Path "$mods\OutfitBodyManager\library\outfits\mine.json"))
$links = @(Get-ChildItem $menu, ([Environment]::GetFolderPath('Desktop')) -Recurse -Filter *.lnk | Where-Object { $_.FullName -match "Outfit|SolaceVI" })
$links | ForEach-Object { Write-Host "    shortcut: $($_.FullName)" }
Check "shortcuts: SolaceVI's only" ($links.Count -and -not @($links | Where-Object { $_.FullName -match "Outfit" }).Count)
Push-Location "$programs\SolaceVI"; $ErrorActionPreference = "Continue"; ("Y`r`n`r`n" | & cmd.exe /d /c "uninstall.bat" 2>&1 | Out-String) | Write-Host; $ErrorActionPreference = "Stop"; Pop-Location
Quietly "$programs\SolaceVI\unins000.exe" @("/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART") "uninstall.bat" 8
Check "uninstalled: no entry, no app, no menu, no shortcuts" (((Entries).Count -eq 0) -and -not (Test-Path "$programs\SolaceVI\SolaceVI.exe") -and -not (Test-Path "$mods\SolaceVI.asi") -and -not (Test-Path "$menu\SolaceVI"))
Check "uninstalled: the saves are still there" (Test-Path "$mods\SolaceVI\library\outfits\mine.json")

Stop-Process -Id $server.Id -Force -ErrorAction SilentlyContinue
if ($fails) { Write-Host "$fails check(s) failed"; exit 1 }
Write-Host "all checks from the old name passed"
