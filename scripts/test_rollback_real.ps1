<#
  Going back to the stable version, and up again, for real (GitHub's windows runner). The player has -From installed (its
  own release zip, its own update.bat) with saves and settings; its update.bat runs as if -Stable were GitHub's latest
  release (only the address it asks is changed, in the test's copy). Then -Stable's own update.bat goes up to -From.
  Checked each way: every file of the version asked for is there byte for byte, the menu in the mods folder is that
  version's, every save and setting is unchanged, ViceHook and other mods stay, the app starts. Nothing is published.
  -Part released  the versions players have, with their own updaters (above)
  -Part setup     -Stable's Setup.exe run over -From, and what its updater asks where VISE brings its own ViceHook
  -Part new       this branch's update.bat: one version by number both ways, a wrong number, and a double-click
#>
param([string]$From = "1.3.8", [string]$Stable = "1.3.2", [string]$Source = ".", [ValidateSet("released", "setup", "new")][string]$Part = "released")
$ErrorActionPreference = "Stop"
$repo = "relevant3131/outfit-body-manager"
$fails = 0
function Check($what, $ok) { if ($ok) { Write-Host "  ok    $what" } else { Write-Host "  FAIL  $what"; $script:fails++ } }
function Get($v, $kind) {
  $z = Join-Path $env:RUNNER_TEMP "obm-$v$kind"
  if (-not (Test-Path $z)) { & curl.exe -fsSL --retry 3 -o $z "https://github.com/$repo/releases/download/v$v/OutfitBodyManager-$v$kind"; if ($LASTEXITCODE) { throw "no download: $v$kind" } }
  return $z
}
function Zip($v, $to) {
  Expand-Archive -LiteralPath (Get $v "-portable.zip") -DestinationPath $to -Force
  foreach ($s in Get-ChildItem -LiteralPath $to -Directory) { if (Test-Path (Join-Path $s.FullName "install.bat")) { return $s.FullName } }
  return $to
}
function Hashes($dir) {
  $h = @{}
  foreach ($f in Get-ChildItem -LiteralPath $dir -Recurse -File) { $h[$f.FullName.Substring($dir.Length).TrimStart('\')] = (Get-FileHash -LiteralPath $f.FullName).Hash }
  return $h
}
function Changed($a, $b) { return @(@($a.Keys | Where-Object { $a[$_] -ne $b[$_] }) + @($b.Keys | Where-Object { -not $a.ContainsKey($_) }) | Sort-Object -Unique) }
function RunUpdate($tool, $to) {
  $u = Join-Path $tool "update.bat"
  $t = [IO.File]::ReadAllText($u)
  if (-not $t.Contains("/releases/latest`"")) { throw "update.bat doesn't ask for the latest release where expected" }
  [IO.File]::WriteAllText($u, $t.Replace("/releases/latest`"", "/releases/tags/v$to`""))
  Push-Location $tool
  $ErrorActionPreference = "Continue"
  try { $o = ("`r`n`r`n`r`n" | & cmd.exe /d /c "update.bat" 2>&1 | Out-String) } finally { Pop-Location; $ErrorActionPreference = "Stop" }
  Write-Host $o
  return $o
}
function Compare-Install($what, $pkg, $v, $before) {
  $want = Hashes $pkg; $have = Hashes $tool
  $bad = @($want.Keys | Where-Object { $have[$_] -ne $want[$_] })
  Check "${what}: every file of $v is in the tool's folder, byte for byte ($($want.Count))" ($bad.Count -eq 0)
  if ($bad) { Write-Host "        $($bad[0..9] -join ', ')" }
  Check "${what}: the menu in the mods folder is $v's" ((Get-FileHash "$mods\OutfitBodyManager.asi").Hash -eq (Get-FileHash (Join-Path $pkg "OutfitBodyManager.asi")).Hash)
  $diff = Changed $before (Hashes "$mods\OutfitBodyManager")
  Check "${what}: every save and setting is unchanged ($($before.Count) files)" ($diff.Count -eq 0)
  if ($diff) { Write-Host "        changed: $($diff -join ', ')" }
  Check "${what}: ViceHook and the other mod are untouched" (((Get-FileHash "$mods\ViceHook.dll").Hash -eq $vh) -and ([IO.File]::ReadAllText("$mods\OtherMod.asi") -eq "other-mod"))
  $c = Get-Content -Raw "$fake\Roaming\OutfitBodyManager\config.json" | ConvertFrom-Json
  Check "${what}: the app's own settings are kept" (($c.tutorial_seen -eq $true) -and ($c.kept -eq "yes"))
  $p = Start-Process -FilePath (Join-Path $tool "OutfitBodyManager.exe") -WorkingDirectory $tool -PassThru
  Start-Sleep -Seconds 8
  Check "${what}: the app starts and stays open" (-not $p.HasExited)
  if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; Start-Sleep -Seconds 1 }
  $diff = Changed $before (Hashes "$mods\OutfitBodyManager")
  Check "${what}: opening the app changed no save or setting" ($diff.Count -eq 0)
  if ($diff) { Write-Host "        changed: $($diff -join ', ')" }
}

$root = Join-Path $env:RUNNER_TEMP "back $From & co (x86)"
$fake = Join-Path $root "home"
$mods = Join-Path $root "Games (x86)\runner\mods"
$tool = Join-Path $fake "Local\Programs\OutfitBodyManager"
New-Item -ItemType Directory -Force -Path "$fake\Local\OutfitBodyManager", "$fake\Roaming\OutfitBodyManager", $mods, $tool | Out-Null
$env:LOCALAPPDATA = "$fake\Local"; $env:APPDATA = "$fake\Roaming"
$pkgFrom = Zip $From (Join-Path $root "from"); $pkgStable = Zip $Stable (Join-Path $root "stable")
Copy-Item -Recurse -Force (Join-Path $pkgFrom "*") $tool
$dll = Join-Path $pkgFrom "vicehook\ViceHook.dll"
if (Test-Path $dll) { Copy-Item $dll "$mods\ViceHook.dll" } else { throw "no ViceHook in $From's package" }
$vh = (Get-FileHash "$mods\ViceHook.dll").Hash
Copy-Item (Join-Path $pkgFrom "OutfitBodyManager.asi") "$mods\OutfitBodyManager.asi"
[IO.File]::WriteAllText("$mods\OtherMod.asi", "other-mod")
& python tests\rollback\seed.py $Source (Split-Path $mods -Parent)
if ($LASTEXITCODE) { throw "couldn't make the saves" }
[IO.File]::WriteAllText("$fake\Local\OutfitBodyManager\loaded.txt", "$mods\OutfitBodyManager.asi|$From`r`n")
[IO.File]::WriteAllLines("$fake\Local\OutfitBodyManager\installs.txt", [string[]]@($mods))
[IO.File]::WriteAllText("$fake\Roaming\OutfitBodyManager\config.json", (@{ game_folder = (Split-Path $mods -Parent); tutorial_seen = $true; migrated = $true; update_check = $false; kept = "yes" } | ConvertTo-Json))
$saves = Hashes "$mods\OutfitBodyManager"
Write-Host "saves and settings: $($saves.Keys -join ', ')"

function RunNew($what, $a) {  # this branch's update.bat, as the app runs it
  Copy-Item -Force "installer\update.bat" (Join-Path $tool "update.bat")
  $ErrorActionPreference = "Continue"
  $argv = @("tests\rollback\run_update.py", (Join-Path $tool "update.bat")) + @($a -split ' ' | Where-Object { $_ })
  try { $o = (& python @argv 2>&1 | Out-String) } finally { $ErrorActionPreference = "Stop" }
  Write-Host "----- $what"; Write-Host $o
  return $o
}
if ($Part -eq "released") {
  Write-Host "==== $From back to $Stable, with $From's own update.bat ===="
  [void](RunUpdate $tool $Stable)
  Compare-Install "back" $pkgStable $Stable $saves
  Write-Host "==== $Stable up to $From again, with $Stable's own update.bat ===="
  [void](RunUpdate $tool $From)
  Compare-Install "up again" $pkgFrom $From $saves
}
if ($Part -eq "setup") {
  Write-Host "==== $Stable's Setup.exe over $From ===="
  # Run silently it can't be told the mods folder: it takes the one in loaded.txt, which it reads from the real profile
  $real = Join-Path ([Environment]::GetFolderPath("LocalApplicationData")) "OutfitBodyManager"
  New-Item -ItemType Directory -Force -Path $real | Out-Null
  Copy-Item -Force "$fake\Local\OutfitBodyManager\loaded.txt" "$real\loaded.txt"
  $log = Join-Path $env:RUNNER_TEMP "setup.log"
  $p = Start-Process -FilePath (Get $Stable "-Setup.exe") -ArgumentList "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/LOG=`"$log`"", "/DIR=`"$tool`"" -PassThru
  if (-not $p.WaitForExit(90000)) { Write-Host "  Setup.exe was still waiting after 90 s"; & taskkill /pid $p.Id /t /f | Out-Null }
  Get-Content $log -Tail 25 | Write-Host
  Compare-Install "Setup.exe" $pkgStable $Stable $saves
  Write-Host "==== VISE: its own ViceHook, none in the mods folder (what $Stable's update says; for reading, not a check) ===="
  Copy-Item -Recurse -Force (Join-Path $pkgFrom "*") $tool
  Move-Item "$mods\ViceHook.dll" "$root\ViceHook.dll"
  [IO.File]::WriteAllText((Join-Path (Split-Path $mods -Parent) "vise_core.dll"), "vise")
  $o = RunUpdate $tool $Stable
  Write-Host "  asks to install ViceHook beside VISE: $($o -match 'Download and install ViceHook now')"
  Write-Host "  put one in without a yes: $(Test-Path "$mods\ViceHook.dll")"
}
if ($Part -eq "new") {
  $v = Join-Path $tool "version.txt"
  foreach ($bad in "1.3", "nonsense", "1.3.2/../latest") {
    $o = RunNew "a wrong number: $bad" "/version $bad"
    Check "`"$bad`" is no version: nothing changed" (($o -match "isn't a version number") -and ((Get-Content -Raw $v).Trim() -eq $From))
  }
  $o = RunNew "a version that was never released" "/version 9.9.9"
  Check "a version that isn't there: nothing changed" (($o -match "Nothing was changed") -and ((Get-Content -Raw $v).Trim() -eq $From))
  [IO.File]::WriteAllText($v, "99.0.0`r`n")
  $o = RunNew "a double-click above the stable version, no answer" ""
  Check "a double-click above the stable version asks, and no answer stays" (($o -match "is the stable, recommended version") -and ($o -match "You stay on 99.0.0") -and ((Get-Content -Raw $v).Trim() -eq "99.0.0"))
  [IO.File]::WriteAllText($v, "$From`r`n")
  [void](RunNew "back to $Stable by number" "/version $Stable")
  Compare-Install "back by number" $pkgStable $Stable $saves
  [void](RunNew "up to $From by number" "/version $From")
  Compare-Install "up by number" $pkgFrom $From $saves
}
if ($fails) { Write-Host "$fails check(s) failed"; exit 1 }
Write-Host "all checks passed"
