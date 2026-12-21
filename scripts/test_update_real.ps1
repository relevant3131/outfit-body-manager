<#
  Updating for real, from released versions to the newest (GitHub's windows runner). For each older version: its own
  portable zip as the player has it (its update.bat, its app, its menu in a mods folder with ViceHook.dll), then its
  update.bat run as a player runs it. Checked: the tool folder is the newest version (version.txt, the app as a folder
  with _internal beside it, and the app starts), and the menu in the mods folder is the newest one, byte for byte.
  LOCALAPPDATA and APPDATA point into the test folder, so nothing outside it is touched.
#>
param([string[]]$From = @("1.3.0", "1.2.1", "1.2.0", "1.1.3"), [switch]$RepoScripts)
$ErrorActionPreference = "Stop"
$repo = "relevant3131/outfit-body-manager"
$latest = ((Invoke-RestMethod -Headers @{ "User-Agent" = "obm-ci" } "https://api.github.com/repos/$repo/releases/latest").tag_name) -replace '^v',''
Write-Host "newest release: $latest"
$fails = 0
function Check($what, $ok) { if ($ok) { Write-Host "  ok    $what" } else { Write-Host "  FAIL  $what"; $script:fails++ } }
function Zip($v, $to) {
  $z = Join-Path $env:RUNNER_TEMP "obm-$v.zip"
  if (-not (Test-Path $z)) { Invoke-WebRequest -UseBasicParsing -Headers @{ "User-Agent" = "obm-ci" } "https://github.com/$repo/releases/download/v$v/OutfitBodyManager-$v-portable.zip" -OutFile $z }
  Expand-Archive -LiteralPath $z -DestinationPath $to -Force
  $d = $to
  foreach ($s in Get-ChildItem -LiteralPath $to -Directory) { if (Test-Path (Join-Path $s.FullName "install.bat")) { $d = $s.FullName } }
  return $d
}
$newest = Zip $latest (Join-Path $env:RUNNER_TEMP "newest")
$newAsi = (Get-FileHash (Join-Path $newest "OutfitBodyManager.asi")).Hash

foreach ($v in $From) {
  Write-Host ""
  Write-Host "==== from $v to $latest ===="
  $root = Join-Path $env:RUNNER_TEMP "upd $v & co (x86)"
  if (Test-Path $root) { Remove-Item -Recurse -Force $root }
  $fake = Join-Path $root "home"
  $mods = Join-Path $root "Games (x86)\vodka\target\release\mods"
  New-Item -ItemType Directory -Force -Path "$fake\Local\OutfitBodyManager", "$fake\Roaming", $mods | Out-Null
  $env:LOCALAPPDATA = "$fake\Local"
  $env:APPDATA = "$fake\Roaming"
  # The player's install: the tool folder where Setup.exe puts it, the menu in their runner's mods folder.
  $tool = Join-Path $fake "Local\Programs\OutfitBodyManager"
  New-Item -ItemType Directory -Force -Path $tool | Out-Null
  $old = Zip $v (Join-Path $root "zip")
  Copy-Item -Recurse -Force (Join-Path $old "*") $tool
  if ($RepoScripts) { foreach ($f in "update.bat", "install.bat") { Copy-Item -Force (Join-Path "installer" $f) (Join-Path $tool $f) } }  # this branch's scripts
  [IO.File]::WriteAllText("$mods\ViceHook.dll", "vicehook")
  Copy-Item (Join-Path $old "OutfitBodyManager.asi") "$mods\OutfitBodyManager.asi"
  [IO.File]::WriteAllText("$mods\OtherMod.asi", "other-mod")
  New-Item -ItemType Directory -Force -Path "$mods\OutfitBodyManager\library\outfits" | Out-Null
  [IO.File]::WriteAllText("$mods\OutfitBodyManager\library\outfits\mine.json", "{}")
  # what the menu writes when the game loads it (1.1.1 and newer), and what install.bat records
  [IO.File]::WriteAllText("$fake\Local\OutfitBodyManager\loaded.txt", "$mods\OutfitBodyManager.asi|$v`r`n")
  [IO.File]::WriteAllLines("$fake\Local\OutfitBodyManager\installs.txt", [string[]]@($mods))
  Check "the $v install has its version" ((Get-Content -Raw (Join-Path $tool "version.txt")).Trim() -eq $v)

  Push-Location $tool
  $ErrorActionPreference = "Continue"
  try { $out = ("`r`n`r`n`r`n" | & cmd.exe /d /c "update.bat" 2>&1 | Out-String) } finally { Pop-Location; $ErrorActionPreference = "Stop" }
  Write-Host "----- update.bat ($v) -----"; Write-Host $out
  if ($out -match "Couldn't reach GitHub" -or $out -match "rate limit") { Write-Host "  (GitHub refused the runner: $v not checked)"; continue }

  Check "the tool folder is $latest now" ((Get-Content -Raw (Join-Path $tool "version.txt")).Trim() -eq $latest)
  Check "the app is there" (Test-Path (Join-Path $tool "OutfitBodyManager.exe"))
  Check "the app's _internal folder is there" (Test-Path (Join-Path $tool "_internal"))
  if (-not $RepoScripts) { Check "the newest update.bat is there" ((Get-FileHash (Join-Path $tool "update.bat")).Hash -eq (Get-FileHash (Join-Path $newest "update.bat")).Hash) }
  Check "the menu in the mods folder is $latest's" ((Get-FileHash "$mods\OutfitBodyManager.asi").Hash -eq $newAsi)
  Check "the player's saves stayed" (Test-Path "$mods\OutfitBodyManager\library\outfits\mine.json")
  Check "other mods stayed" ((Test-Path "$mods\OtherMod.asi") -and (Test-Path "$mods\ViceHook.dll"))
  Check "no second menu left in the mods folder" (@(Get-ChildItem -LiteralPath $mods -Filter "OutfitBodyManager*.asi").Count -eq 1)
  # the app starts (and stays up) from the updated folder
  $p = Start-Process -FilePath (Join-Path $tool "OutfitBodyManager.exe") -WorkingDirectory $tool -PassThru
  Start-Sleep -Seconds 12
  $up = -not $p.HasExited
  if (-not $up) { Write-Host "  the app exited with code $($p.ExitCode)" }
  Check "the updated app starts and stays open" $up
  if ($up) { Stop-Process -Id $p.Id -Force }
  Start-Sleep -Seconds 2
}
if ($fails) { Write-Host "$fails check(s) failed"; exit 1 }
Write-Host "all update checks passed"
