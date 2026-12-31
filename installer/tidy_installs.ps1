<#
  SolaceVI - after the menu went into the mods folder the player picked (install.bat runs it, 1.1.3).

  The menu may be in other folders too: a second runner's mods folder, or a folder that was only tried. Here:
   - outfits and body types saved in such a folder are copied into the picked folder's library (none is overwritten);
   - a menu in another runner's mods folder stays (2.0.1); one in a folder no runner loads is offered for removal;
   - installs.txt lists the picked folder, then the others with the menu, so an uninstall finds them all.

  -Keep <dir>     the mods folder the player picked (the menu is in it now)
#>
param([string]$Keep)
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
foreach ($r in @("victory", "darner", "larp", "VODKA", "vodka-continued")) { Add (Join-Path $env:LOCALAPPDATA "$r\mods") }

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

# 2.0.1 (pasta: larp-more-better's own folder, picked minutes before, was called a bug's leftover when Vodka Continued's got the
# menu too): a folder a runner loads mods from keeps its menu, since people play with more than one runner. That's one with
# ViceHook, VISE or another mod in it, one of the runners' own in AppData, or one beside a runner's program.
$spec = $null
try { $spec = [IO.File]::ReadAllText((Join-Path $PSScriptRoot "runners.json")) | ConvertFrom-Json } catch { }
function RunnersFolder($d) {
  foreach ($r in @($spec.runners)) { foreach ($rel in @($r.appdata)) { if ($rel -and (Same (Full (Join-Path $env:LOCALAPPDATA $rel)) $d)) { return $true } } }
  if (Test-Path -LiteralPath (Join-Path $d "ViceHook.dll")) { return $true }
  if (@(Get-ChildItem -LiteralPath $d -Filter "*.asi" -File | Where-Object { $_.Name -notlike "SolaceVI*" -and $_.Name -notlike "OutfitBodyManager*" -and $_.Name -ne "OutfitManager.asi" }).Count) { return $true }
  $beside = @(Split-Path $d -Parent); $beside += (Join-Path $beside[0] "bin")
  foreach ($b in $beside) {
    if (Test-Path -LiteralPath (Join-Path $b "vise_core.dll")) { return $true }
    foreach ($fi in @(Get-ChildItem -LiteralPath $b -Filter "*.exe" -File)) {
      foreach ($r in @($spec.runners)) { foreach ($pat in @($r.exes)) { if ($pat -and ($fi.Name -like $pat)) { return $true } } }
    }
  }
  return $false
}
$keepAlso = @($withMenu | Where-Object { RunnersFolder $_ })
$stray = @($withMenu | Where-Object { -not (RunnersFolder $_) })
if ($copied) {
  Write-Host ""
  Write-Host "  $copied saved outfit(s) and body type(s) from another folder are in your library now too."
}
if ($keepAlso.Count) {
  Write-Host ""
  Write-Host "  The menu is in your other runner's mods folder too, and it stays there:"
  foreach ($d in $keepAlso) { Write-Host "    $d" }
  Write-Host "  To update that one, run this again and pick that folder."
}
if ($stray.Count) {
  Write-Host ""
  Write-Host "  The menu is also in another folder, and no runner I know loads mods from it:"
  foreach ($d in $stray) { Write-Host "    $d" }
  Write-Host ""
  $yes = Read-Host "  Take the menu out of $(if ($stray.Count -eq 1) {'that folder'} else {'those folders'})? Your saves stay. [Y/N]"
  if ($yes -match '^[Yy]') {
    foreach ($d in $stray) {
      foreach ($n in $ourNames) {
        Remove-Item -LiteralPath (Join-Path $d "$n.asi") -Force
        Get-ChildItem -LiteralPath $d -Filter "$n-old-*.bak" | Remove-Item -Force
      }
      if ((MenuIn $d).Count) { Write-Host "  Couldn't take it out of $d (close the game first)."; $keepAlso += $d }
      else { Write-Host "  Taken out of $d" }
    }
  } else { $keepAlso += $stray }
}

[IO.File]::WriteAllLines($inst, [string[]](@($Keep) + $keepAlso))
exit 0
