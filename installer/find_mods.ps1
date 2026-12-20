<#
  Outfit & Body Manager - finds the game's mods folders (install.bat runs it).
  Prints one line per mods folder that exists: "<folder>|<1 if ViceHook.dll is in it, else 0>".
  Looks where the emulators keep theirs (as ViceHook's installer does), where this tool and older installs put things
  before, and in any folder given as an argument (the folder the emulator runs from, or the mods folder itself).
#>
param([string[]]$Extra = @())
$ErrorActionPreference = "SilentlyContinue"
$cands = New-Object System.Collections.Generic.List[string]
function Add($p) { if ($p) { $cands.Add($p.Trim().Trim('"')) } }
foreach ($e in $Extra) { Add $e; Add (Join-Path $e "mods") }
$la = $env:LOCALAPPDATA
foreach ($f in @((Join-Path $la "OutfitBodyManager\installs.txt"))) {
  if (Test-Path -LiteralPath $f) { foreach ($l in [IO.File]::ReadAllLines($f)) { if ($l.Trim()) { Add ($l.Split('|')[-1]) } } }
}
# 1.1.1: the game folder the desktop app is pointed at (it may be one none of the places below cover)
try {
  $cfg = Get-Content -Raw -LiteralPath (Join-Path $env:APPDATA "OutfitBodyManager\config.json") | ConvertFrom-Json
  if ($cfg.game_folder) { Add $cfg.game_folder; Add (Join-Path $cfg.game_folder "mods") }
} catch { }
Add (Join-Path $la "victory\mods")
if ($env:DARNER_HOME) { Add (Join-Path $env:DARNER_HOME "mods") }
Add (Join-Path $la "darner\mods")
Add (Join-Path $la "larp\mods")
Add $env:LARP_MODS_DIR
Add (Join-Path $la "VODKA\mods")
$seen = @{}
# 1.1.1: the folder the game really loaded the menu from last time (the menu writes it down when it starts): always
# installed into, whatever it's called.
$loaded = Join-Path $la "OutfitBodyManager\loaded.txt"
if (Test-Path -LiteralPath $loaded) {
  try {
    $asi = ([IO.File]::ReadAllLines($loaded)[0]).Split('|')[0]
    $dir = [IO.Path]::GetFullPath((Split-Path $asi -Parent)).TrimEnd('\')
    if (Test-Path -LiteralPath $dir -PathType Container) { $seen[$dir.ToLowerInvariant()] = 1; Write-Output ($dir + "|1") }
  } catch { }
}
foreach ($c in $cands) {
  if (-not $c) { continue }
  try { $full = [IO.Path]::GetFullPath($c).TrimEnd('\') } catch { continue }
  if (-not (Test-Path -LiteralPath $full -PathType Container)) { continue }
  if ((Split-Path $full -Leaf) -ne "mods" -and -not (Test-Path -LiteralPath (Join-Path $full "ViceHook.dll"))) { continue }
  $k = $full.ToLowerInvariant()
  if ($seen.ContainsKey($k)) { continue }
  $seen[$k] = 1
  $vh = if (Test-Path -LiteralPath (Join-Path $full "ViceHook.dll")) { "1" } else { "0" }
  Write-Output ($full + "|" + $vh)
}
