<#
  Outfit & Body Manager - asks which mods folder to install into, before anything is installed (install.bat runs it).

  1.1.3: the folder is the player's choice, checked. Before, install.bat put the menu (and ViceHook's installer put
  ViceHook) into whatever mods folders it guessed, before asking anything: players whose runner loads mods from another
  folder got a menu the game never loaded.

  The right folder is the mods folder the player's runner (VIctory, Darner, LARP, VODKA...) loads mods from: the one with
  ViceHook.dll and their other .asi mods in it. The folders found on this PC are listed with what's in them, the best
  first; the player presses Enter to pick in a folder window, types a number from the list, or pastes a path. A folder
  that can't be a mods folder is refused; one with no sign of being the runner's is only taken after a yes.

  -Out <file>   the chosen folder is written there (nothing written: the player stopped)
  -Given <dir>  the folder Setup.exe's first page or install.bat's argument named: checked, and used without a
                question when it's plainly a mods folder (the runner's folder means its mods folder)
  -Extra <dir>  a folder to offer in the list
  -Update       update.bat's run: the folder the game loaded the menu from last time is used with no question;
                without one the player is asked, as in a first install
#>
param([string]$Out = "", [string]$Extra = "", [string]$Given = "", [switch]$Update)
$ErrorActionPreference = "SilentlyContinue"
$la = $env:LOCALAPPDATA
$state = Join-Path $la "OutfitBodyManager"

function Full($p) {
  if (-not $p) { return $null }
  try { return [IO.Path]::GetFullPath($p.Trim().Trim('"')).TrimEnd('\') } catch { return $null }
}
function Same($a, $b) { return $a -and $b -and ($a.ToLowerInvariant() -eq $b.ToLowerInvariant()) }

# The runners' own mods folders (as ViceHook's installer knows them).
$runners = [ordered]@{}
$runners[(Full (Join-Path $la "victory\mods"))] = "VIctory"
if ($env:DARNER_HOME) { $runners[(Full (Join-Path $env:DARNER_HOME "mods"))] = "Darner" }
$runners[(Full (Join-Path $la "darner\mods"))] = "Darner"
$runners[(Full (Join-Path $la "larp\mods"))] = "LARP"
if ($env:LARP_MODS_DIR) { $runners[(Full $env:LARP_MODS_DIR)] = "LARP" }
$runners[(Full (Join-Path $la "VODKA\mods"))] = "VODKA"

# Where the game really loaded the menu from last time (the menu writes it down when it starts, since 1.1.1).
$loaded = $null
$lf = Join-Path $state "loaded.txt"
if (Test-Path -LiteralPath $lf) {
  try { $loaded = Full (Split-Path (([IO.File]::ReadAllLines($lf)[0]).Split('|')[0]) -Parent) } catch { }
  if ($loaded -and -not (Test-Path -LiteralPath $loaded -PathType Container)) { $loaded = $null }
}

function Inspect($dir) {
  $i = [ordered]@{ Dir = $dir; VH = $false; Asi = 0; Obm = $false; Runner = ""; Loaded = $false; Exe = $false }
  $i.VH = Test-Path -LiteralPath (Join-Path $dir "ViceHook.dll")
  $i.Obm = Test-Path -LiteralPath (Join-Path $dir "OutfitBodyManager.asi")
  $i.Asi = @(Get-ChildItem -LiteralPath $dir -Filter "*.asi" -File | Where-Object { $_.Name -notlike "OutfitBodyManager*" -and $_.Name -ne "OutfitManager.asi" }).Count
  foreach ($k in $runners.Keys) { if (Same $k $dir) { $i.Runner = $runners[$k] } }
  $i.Loaded = Same $loaded $dir
  $parent = Split-Path $dir -Parent
  if ($parent) { $i.Exe = @(Get-ChildItem -LiteralPath $parent -Filter "*.exe" -File).Count -gt 0 }
  return [pscustomobject]$i
}
function Signs($i) {
  $s = @()
  if ($i.Loaded) { $s += "the game loaded the menu from it last time" }
  if ($i.VH) { $s += "ViceHook.dll is in it" }
  if ($i.Asi -gt 0) { $s += "$($i.Asi) other mod$(if ($i.Asi -ne 1) {'s'}) (.asi)" }
  if ($i.Runner) { $s += "it's $($i.Runner)'s mods folder" }
  return $s
}
function Score($i) { return ([int]$i.Loaded * 100) + ([int]$i.VH * 20) + [math]::Min($i.Asi, 9) + ([int]($i.Runner -ne "") * 1) + [int]$i.Obm }

# A folder that can't be the mods folder: why, or "" when it can be.
function Wrong($dir) {
  $root = [IO.Path]::GetPathRoot($dir)
  if (Same $root.TrimEnd('\') $dir) { return "that's a whole drive" }
  $no = @{
    "your user folder" = $env:USERPROFILE; "your Desktop" = [Environment]::GetFolderPath("Desktop");
    "your Documents" = [Environment]::GetFolderPath("MyDocuments"); "your Downloads" = (Join-Path $env:USERPROFILE "Downloads");
    "Program Files" = $env:ProgramFiles; "Program Files (x86)" = ${env:ProgramFiles(x86)}; "Windows" = $env:windir;
    "AppData\Local" = $la; "AppData\Roaming" = $env:APPDATA; "the temp folder" = $env:TEMP
  }
  foreach ($k in $no.Keys) { if (Same (Full $no[$k]) $dir) { return "that's $k" } }
  if ((Test-Path -LiteralPath (Join-Path $dir "install.bat")) -and (Test-Path -LiteralPath (Join-Path $dir "OutfitBodyManager.exe"))) {
    return "that's where Outfit & Body Manager itself is, not your game's mods folder"
  }
  if (Same (Split-Path $dir -Leaf) "OutfitBodyManager") {
    $up = Split-Path $dir -Parent
    if ((Test-Path -LiteralPath (Join-Path $up "OutfitBodyManager.asi")) -or (Test-Path -LiteralPath (Join-Path $up "ViceHook.dll"))) {
      return "that's the menu's own folder inside the mods folder: pick the mods folder around it"
    }
  }
  return ""
}

function Done($dir) {
  # In the console's code page, so a folder name with accents reads back whole in install.bat.
  if ($Out) { [IO.File]::WriteAllText($Out, $dir, [Text.Encoding]::GetEncoding([Globalization.CultureInfo]::CurrentCulture.TextInfo.OEMCodePage)) }
  exit 0
}

if ($Update -and $loaded) { Done $loaded }

if ($Given) {
  $g = Full $Given
  if ($g -and (Test-Path -LiteralPath $g -PathType Container)) {
    $i = Inspect $g
    if (-not (Signs $i).Count -and (Test-Path -LiteralPath (Join-Path $g "mods") -PathType Container)) { $g = Full (Join-Path $g "mods"); $i = Inspect $g }
    $why = Wrong $g
    if ($why) {
      Write-Host "  $g can't be your mods folder: $why."
    } elseif ((Signs $i).Count -or $i.Obm) {
      Write-Host ""
      Write-Host "  Your mods folder: $g"
      Done $g
    } else {
      Write-Host ""
      Write-Host "  $g has no ViceHook.dll and no other mods in it, and it isn't a runner's mods folder I know."
      $yes = Read-Host "  Install into it anyway? [Y/N]"
      if ($yes -match '^[Yy]') { Done $g }
    }
  } else { Write-Host "  The folder $Given doesn't exist." }
  Write-Host ""
}

# The folders found on this PC.
$cands = New-Object System.Collections.Generic.List[string]
function Add($p) { $f = Full $p; if ($f -and (Test-Path -LiteralPath $f -PathType Container) -and -not ($cands | Where-Object { Same $_ $f })) { $cands.Add($f) } }
if ($loaded) { Add $loaded }
if ($Extra) { Add (Join-Path $Extra "mods"); if (Test-Path -LiteralPath (Join-Path $Extra "ViceHook.dll")) { Add $Extra } }
$inst = Join-Path $state "installs.txt"
if (Test-Path -LiteralPath $inst) { foreach ($l in [IO.File]::ReadAllLines($inst)) { if ($l.Trim()) { Add ($l.Split('|')[-1]) } } }
try {
  $cfg = Get-Content -Raw -LiteralPath (Join-Path $env:APPDATA "OutfitBodyManager\config.json") | ConvertFrom-Json
  if ($cfg.game_folder) { Add $cfg.game_folder; Add (Join-Path $cfg.game_folder "mods") }
} catch { }
foreach ($k in $runners.Keys) { Add $k }
$found = @($cands | ForEach-Object { Inspect $_ } | Where-Object { (Split-Path $_.Dir -Leaf) -eq "mods" -or $_.VH -or $_.Loaded -or $_.Obm } |
  Sort-Object -Property @{ Expression = { Score $_ }; Descending = $true })

Write-Host ""
Write-Host "  ---- Step 1 of 3: your mods folder -------------------------------------------------------"
Write-Host ""
if ($Update) {
  Write-Host "  Before updating, check which mods folder the menu goes in."
  Write-Host ""
}
Write-Host "  Pick the mods folder your runner (VIctory, Darner, LARP, VODKA...) loads your mods from: the one with"
Write-Host "  ViceHook.dll and your other .asi mods in it. Everything goes in there, and nowhere else."
Write-Host ""
if ($found.Count) {
  Write-Host "  Mods folders on this PC:"
  for ($n = 0; $n -lt $found.Count; $n++) {
    $s = Signs $found[$n]
    $what = if ($s.Count) { ($s -join ", ") } else { "empty: no ViceHook.dll and no mods in it" }
    Write-Host ("   {0}. {1}" -f ($n + 1), $found[$n].Dir)
    Write-Host ("      {0}" -f $what)
  }
  Write-Host ""
}

while ($true) {
  $ask = if ($found.Count) { "  Type a number from the list, paste a folder, or just press Enter to choose it in a window: " }
         else { "  Paste your mods folder, or just press Enter to choose it in a window: " }
  $raw = Read-Host $ask
  if ($raw -eq $null) { exit 1 }
  $raw = $raw.Trim().Trim('"')
  $pick = $null
  if ($raw -eq "" -and [Console]::IsInputRedirected) { exit 1 }  # no one to show a folder window to
  if ($raw -eq "") {
    try {
      Add-Type -AssemblyName System.Windows.Forms
      $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
      $dlg.Description = "Pick the mods folder your runner loads mods from (the one with ViceHook.dll and your other .asi mods)"
      $dlg.ShowNewFolderButton = $false
      if ($found.Count) { $dlg.SelectedPath = $found[0].Dir } else { $dlg.SelectedPath = $la }
      if ($dlg.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) { $pick = Full $dlg.SelectedPath }
      else { Write-Host "  No folder picked."; Write-Host ""; $again = Read-Host "  Stop here without installing anything? [Y/N]"; if ($again -match '^[Yy]') { exit 1 }; continue }
    } catch {
      Write-Host "  The folder window didn't open here. Paste the folder instead."
      continue
    }
  } elseif ($raw -match '^\d+$' -and [int]$raw -ge 1 -and [int]$raw -le $found.Count) {
    $pick = $found[[int]$raw - 1].Dir
  } elseif ($raw -match '^(q|quit|stop|exit)$') {
    exit 1
  } else {
    $pick = Full $raw
  }
  if (-not $pick -or -not (Test-Path -LiteralPath $pick -PathType Container)) { Write-Host "  That folder doesn't exist. Try again."; Write-Host ""; continue }
  # The runner's own folder picked: its mods folder is the one.
  $i = Inspect $pick
  if (-not (Signs $i).Count -and (Test-Path -LiteralPath (Join-Path $pick "mods") -PathType Container)) {
    $pick = Full (Join-Path $pick "mods")
    Write-Host "  Using the mods folder in it: $pick"
    $i = Inspect $pick
  }
  $why = Wrong $pick
  if ($why) { Write-Host "  That can't be your mods folder: $why. Pick the mods folder your runner loads from."; Write-Host ""; continue }
  $s = Signs $i
  if (-not $s.Count) {
    Write-Host ""
    Write-Host "  $pick has no ViceHook.dll and no other mods in it, and it isn't a runner's mods folder I know."
    Write-Host "  The game only loads the menu from the mods folder your runner uses. If you've never installed a mod"
    Write-Host "  before, this can still be right."
    $yes = Read-Host "  Use this folder anyway? [Y/N]"
    if ($yes -notmatch '^[Yy]') { Write-Host ""; continue }
  } elseif ($loaded -and -not $i.Loaded) {
    Write-Host ""
    Write-Host "  The game loaded the menu from another folder last time: $loaded"
    $yes = Read-Host "  Use the folder you picked instead? [Y/N]"
    if ($yes -notmatch '^[Yy]') { Write-Host ""; continue }
  }
  Write-Host ""
  Write-Host "  Installing into: $pick"
  Done $pick
}
