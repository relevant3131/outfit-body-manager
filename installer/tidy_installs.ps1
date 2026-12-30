<#
  SolaceVI - after the menu went into the mods folder the player picked (install.bat runs it, 1.1.3).

  Installers before 1.1.3 put the menu into the mods folders they guessed, before the player picked one: when the
  runner loads mods from another folder, the game never loaded the menu, and the desktop app kept its library in the
  wrong folder. Here:
   - outfits and body types saved in such a folder are copied into the picked folder's library (none is overwritten);
   - the menu file in those folders is offered for removal (the game doesn't load it from there);
   - a player this happened to is told plainly that it was a bug and that it's fixed, here and once in game and in
     the app (install_fixed.txt, config.json's install_fixed_note), only in the next few versions;
   - installs.txt lists the picked folder, so updates go there.

  -Keep <dir>     the mods folder the player picked (the menu is in it now)
  -HadMenu 0|1    1 when the menu was already in that folder before this install
#>
param([string]$Keep, [string]$HadMenu = "0")
$ErrorActionPreference = "SilentlyContinue"
$state = Join-Path $env:LOCALAPPDATA "SolaceVI"
New-Item -ItemType Directory -Force -Path $state | Out-Null
function Full($p) { if (-not $p) { return $null }; try { return [IO.Path]::GetFullPath($p.Trim().Trim('"')).TrimEnd('\') } catch { return $null } }
function Same($a, $b) { return $a -and $b -and ($a.ToLowerInvariant() -eq $b.ToLowerInvariant()) }
$Keep = Full $Keep
if (-not $Keep) { exit 0 }

# Every folder an earlier install or the app used.
$was = New-Object System.Collections.Generic.List[string]
function Add($p) { $f = Full $p; if ($f -and -not (Same $f $Keep) -and -not ($was | Where-Object { Same $_ $f })) { $was.Add($f) } }
$inst = Join-Path $state "installs.txt"
if (Test-Path -LiteralPath $inst) { foreach ($l in [IO.File]::ReadAllLines($inst)) { if ($l.Trim()) { Add ($l.Split('|')[-1]) } } }
$cfgFile = Join-Path $env:APPDATA "SolaceVI\config.json"
try { $cfg = Get-Content -Raw -LiteralPath $cfgFile | ConvertFrom-Json; if ($cfg.game_folder) { Add $cfg.game_folder; Add (Join-Path $cfg.game_folder "mods") } } catch { }
foreach ($r in @("victory", "darner", "larp", "VODKA")) { Add (Join-Path $env:LOCALAPPDATA "$r\mods") }

$ourNames = @("SolaceVI", "OutfitBodyManager")  # the menu's own name, and the one it had before 2.0.0
function MenuIn($d) { return @($ourNames | ForEach-Object { Join-Path $d "$_.asi" } | Where-Object { Test-Path -LiteralPath $_ }) }
$withMenu = @($was | Where-Object { (MenuIn $_).Count })
$libs = @($was | ForEach-Object { $d = $_; $ourNames | ForEach-Object { Join-Path $d "$_\library" } } | Where-Object { Test-Path -LiteralPath $_ -PathType Container })

# Outfits and body types saved in another folder: into the picked folder's library too.
$copied = 0
$lib = Join-Path $Keep "SolaceVI\library"
foreach ($from in $libs) {
  foreach ($f in @(Get-ChildItem -LiteralPath $from -Recurse -File)) {
    $rel = $f.FullName.Substring($from.Length).TrimStart('\')
    $to = Join-Path $lib $rel
    if (Test-Path -LiteralPath $to) { continue }
    New-Item -ItemType Directory -Force -Path (Split-Path $to -Parent) | Out-Null
    Copy-Item -LiteralPath $f.FullName -Destination $to
    if (Test-Path -LiteralPath $to) { $copied++ }
  }
}

$victim = $withMenu.Count -gt 0 -and $HadMenu -ne "1"
$keepAlso = @()
if ($withMenu.Count) {
  Write-Host ""
  if ($victim) {
    Write-Host "  An earlier version of this installer put the menu in another folder before you picked yours, so the game"
    Write-Host "  never loaded it. That was a bug in the installer, and it's fixed: the menu is in your mods folder now."
  } else {
    Write-Host "  The menu is also in another folder, which isn't the one you picked:"
  }
  foreach ($d in $withMenu) { Write-Host "    $d" }
  if ($copied) { Write-Host "  $copied saved outfit(s) and body type(s) from there are in your library now too." }
  Write-Host ""
  $yes = Read-Host "  Take the menu out of $(if ($withMenu.Count -eq 1) {'that folder'} else {'those folders'})? Your saves stay. [Y/N]"
  if ($yes -match '^[Yy]') {
    foreach ($d in $withMenu) {
      foreach ($n in $ourNames) {
        Remove-Item -LiteralPath (Join-Path $d "$n.asi") -Force
        Get-ChildItem -LiteralPath $d -Filter "$n-old-*.bak" | Remove-Item -Force
      }
      if ((MenuIn $d).Count) { Write-Host "  Couldn't take it out of $d (close the game first)."; $keepAlso += $d }
      else { Write-Host "  Taken out of $d" }
    }
  } else { $keepAlso = $withMenu }
} elseif ($copied) {
  Write-Host "  $copied saved outfit(s) and body type(s) from another folder are in your library now too."
}

[IO.File]::WriteAllLines($inst, [string[]](@($Keep) + $keepAlso))
if ($victim) {
  # Read once by the in-game menu and the app (1.1.3 to 1.1.x only), then gone.
  [IO.File]::WriteAllText((Join-Path $state "install_fixed.txt"), $Keep)
  try {
    $c = [ordered]@{}
    try { $o = Get-Content -Raw -LiteralPath $cfgFile | ConvertFrom-Json; $o.psobject.Properties | ForEach-Object { $c[$_.Name] = $_.Value } } catch { }
    $c["install_fixed_note"] = $true
    New-Item -ItemType Directory -Force -Path (Split-Path $cfgFile) | Out-Null
    [IO.File]::WriteAllText($cfgFile, ($c | ConvertTo-Json))
  } catch { }
}
exit 0
