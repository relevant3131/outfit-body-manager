<#
  SolaceVI - asks which mods folder to install into, before anything is installed (install.bat runs it).

  1.1.3: the folder is the player's choice, checked. Before, install.bat put the menu (and ViceHook's installer put
  ViceHook) into whatever mods folders it guessed, before asking anything: players whose runner loads mods from another
  folder got a menu the game never loaded.

  The right folder is the mods folder the player's runner loads mods from: the one with
  ViceHook.dll and their other .asi mods in it. The folders found on this PC are listed with what's in them, the best
  first; the player presses Enter to pick in a folder window, types a number from the list, or pastes a path. A folder
  that can't be a mods folder is refused; one with no sign of being the runner's is only taken after a yes.

  -Out <file>   the chosen folder is written there (nothing written: the player stopped). 1.4.4: with VISE installed for
                that runner, <file>.vise names VISE's folder and <file>.second each folder with a ViceHook.dll besides VISE's
  -Given <dir>  the folder Setup.exe's first page or install.bat's argument named: checked, and used without a
                question when it's plainly a mods folder (the runner's folder means its mods folder)
  -Extra <dir>  a folder to offer in the list
  -Update       update.bat's run: the folder the game loaded the menu from last time is used with no question;
                without one the player is asked, as in a first install
#>
param([string]$Out = "", [string]$Extra = "", [string]$Given = "", [switch]$Update)
$ErrorActionPreference = "SilentlyContinue"
$la = $env:LOCALAPPDATA
$state = Join-Path $la "SolaceVI"
$ourNames = @("SolaceVI", "OutfitBodyManager")  # the menu's own name, and the one it had before 2.0.0
function HasMenu($dir) { return [bool]@($ourNames | Where-Object { Test-Path -LiteralPath (Join-Path $dir "$_.asi") }).Count }

function Full($p) {
  if (-not $p) { return $null }
  try { return [IO.Path]::GetFullPath($p.Trim().Trim('"')).TrimEnd('\') } catch { return $null }
}
function Same($a, $b) { return $a -and $b -and ($a.ToLowerInvariant() -eq $b.ToLowerInvariant()) }

# The runners' own mods folders. 1.3.5: from runners.json, the list the app and the Linux installer read too (one more
# runner is one more entry there), and the mods folder beside each runner program found on this PC.
$runners = [ordered]@{}
$spec = $null
try { $spec = [IO.File]::ReadAllText((Join-Path $PSScriptRoot "runners.json")) | ConvertFrom-Json } catch { }
function Expand-T($t) {
  $o = $t
  foreach ($m in [regex]::Matches($t, '%([A-Za-z0-9_()]+)%')) {
    $v = [Environment]::GetEnvironmentVariable($m.Groups[1].Value)
    if (-not $v) { return $null }
    $o = $o.Replace($m.Value, $v)
  }
  if (-not $o) { return $null }
  return $o
}
function RunnerOf($name) {
  if (-not $spec) { return $null }
  foreach ($r in $spec.runners) { foreach ($pat in @($r.exes)) { if ($pat -and ($name -like $pat)) { return $r } } }
  return $null
}
function Beside($exeDir) {
  $o = @()
  if ((Split-Path $exeDir -Leaf) -eq "bin") { $o += (Join-Path (Split-Path $exeDir -Parent) "mods") }
  $o += (Join-Path $exeDir "mods")
  return $o
}
function LabelFor($r, $exeDir) {
  $root = if ((Split-Path $exeDir -Leaf) -eq "bin") { Split-Path $exeDir -Parent } else { $exeDir }
  foreach ($x in $spec.runners) { foreach ($m in @($x.marks)) { if ($m -and (Test-Path -LiteralPath (Join-Path $root $m))) { return $x.name } } }
  return $r.name
}
function AddRunner($dir, $name) { $f = Full $dir; if ($f -and -not $runners.Contains($f)) { $runners[$f] = $name } }
# 1.4.4: the mods folders a runner loads wherever its program is (AppData, a variable, its launcher's), and the programs.
$own = @{}       # mods folder (lower case) -> the names of the runners that load it
$programs = @()  # @(the runner's folder, its name)
$walked = $false
$toMake = @()    # 2.0.1: @(mods folder, its runner's name): a runner that's here with no mods folder yet (pasta's Vodka Continued)
function AddOwn($dir, $name) { AddRunner $dir $name; $f = Full $dir; if ($f) { $k = $f.ToLowerInvariant(); $own[$k] = @($own[$k]) + $name } }
function JsonKey($file, $keys) {
  $f = Expand-T $file
  if (-not $f -or -not (Test-Path -LiteralPath $f)) { return $null }
  try { $o = [IO.File]::ReadAllText($f) | ConvertFrom-Json; foreach ($k in $keys.Split('.')) { $o = $o.$k }; if ($o -is [string] -and $o) { return $o } } catch { }
  return $null
}
function AddProgram($exeDir, $name) {
  $d = Full $exeDir
  if ($d -and (Split-Path $d -Leaf) -eq "bin") { $d = Split-Path $d -Parent }
  if ($d -and -not ($script:programs | Where-Object { (Same $_[0] $d) -and $_[1] -eq $name })) { $script:programs += ,@($d, $name) }
}
if ($spec) {
  foreach ($r in $spec.runners) {
    foreach ($rel in @($r.appdata)) { if ($rel -and $la) { AddOwn (Join-Path $la $rel) $r.name } }
    foreach ($e in @($r.env)) { if ($e) { $v = [Environment]::GetEnvironmentVariable($e[0]); if ($v) { AddOwn $(if ($e[1]) { Join-Path $v $e[1] } else { $v }) $r.name } } }
    foreach ($c in @($r.config)) { if ($c) { $v = JsonKey $c[0] $c[1]; if ($v) { AddOwn $v $r.name } } }
  }
} else {
  $runners[(Full (Join-Path $la "victory\mods"))] = "VIctory"
  if ($env:DARNER_HOME) { $runners[(Full (Join-Path $env:DARNER_HOME "mods"))] = "Darner" }
  $runners[(Full (Join-Path $la "darner\mods"))] = "Darner"
  $runners[(Full (Join-Path $la "larp\mods"))] = "LARP"
  if ($env:LARP_MODS_DIR) { $runners[(Full $env:LARP_MODS_DIR)] = "LARP" }
  $runners[(Full (Join-Path $la "VODKA\mods"))] = "VODKA"
}
# The runners' programs, wherever they are (a few folders deep in the places runners get put): the mods folder beside
# each that has one. A breadth-first walk with a limit, so it takes a few seconds at most.
function FindRunners {
  if (-not $spec -or $script:walked) { return }
  $script:walked = $true
  $skip = @{}; foreach ($n in @($spec.skip)) { $skip[$n.ToLowerInvariant()] = 1 }
  $roots = @()
  foreach ($f in @($spec.find_in)) {
    if ($f.dir -eq "drives") {
      if ($env:SVI_TEST_DRIVES) { foreach ($d in $env:SVI_TEST_DRIVES.Split(';')) { $roots += ,@($d, [int]$f.depth) } }  # the tests' stand-in drives
      else { foreach ($d in [IO.DriveInfo]::GetDrives()) { if ($d.DriveType -eq 'Fixed' -and $d.IsReady) { $roots += ,@($d.RootDirectory.FullName, [int]$f.depth) } } }
    } else { $p = Expand-T $f.dir; if ($p -and (Test-Path -LiteralPath $p -PathType Container)) { $roots += ,@($p, [int]$f.depth) } }
  }
  $most = if ($spec.most_folders) { [int]$spec.most_folders } else { 40000 }
  $q = New-Object System.Collections.Generic.Queue[object]
  $seenD = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
  foreach ($r in $roots) { $q.Enqueue(@($r[0], 0, $r[1])) }
  $n = 0
  while ($q.Count -and $n -lt $most) {
    $item = $q.Dequeue(); $dir = $item[0]; $depth = $item[1]; $lim = $item[2]
    if (-not $seenD.Add($dir)) { continue }
    $n++
    try {
      foreach ($fi in [IO.Directory]::EnumerateFiles($dir, "*.exe")) {
        $r = RunnerOf ([IO.Path]::GetFileName($fi))
        if ($r) {
          AddProgram $dir $r.name
          $there = @(Beside $dir | Where-Object { Test-Path -LiteralPath $_ -PathType Container })
          foreach ($m in $there) { AddRunner $m (LabelFor $r $dir) }
          $first = Full (@(Beside $dir)[0])
          if (-not $there.Count -and -not ($script:toMake | Where-Object { Same $_[0] $first })) { $script:toMake += ,@($first, (LabelFor $r $dir)) }
        }
      }
      if ($depth -lt $lim) {
        foreach ($sub in [IO.Directory]::EnumerateDirectories($dir)) {
          $leaf = [IO.Path]::GetFileName($sub)
          if ($skip.ContainsKey($leaf.ToLowerInvariant()) -or $leaf.StartsWith('.')) { continue }
          if ([IO.File]::GetAttributes($sub) -band [IO.FileAttributes]::ReparsePoint) { continue }
          $q.Enqueue(@($sub, ($depth + 1), $lim))
        }
      }
    } catch { }
  }
}
# A runner's own folder (its program in it, in its bin folder or in target\release): the mods folder it loads first.
function RunnerModsOf($dir) {
  foreach ($d in @($dir, (Join-Path $dir "bin"), (Join-Path $dir "target\release"))) {
    if (-not (Test-Path -LiteralPath $d -PathType Container)) { continue }
    foreach ($fi in @(Get-ChildItem -LiteralPath $d -Filter "*.exe" -File)) {
      $r = RunnerOf $fi.Name
      if ($r) { return @(@(Beside $d)[0], (LabelFor $r $d)) }
    }
  }
  return $null
}

# VISE beside a runner (vise_core.dll) brings its own ViceHook.dll, and two in one game crash it: no second one goes in
# (1.3.5). 1.4.4: only a VISE that has its ViceHook counts, since without one the menu needs ViceHook's own.
function ViseIn($d) {
  return $d -and (Test-Path -LiteralPath (Join-Path $d "vise_core.dll")) -and
    ((Test-Path -LiteralPath (Join-Path $d "ViceHook.dll")) -or (Test-Path -LiteralPath (Join-Path (Join-Path $d "plugins") "ViceHook.dll")))
}
function ViseAt($root) { foreach ($d in @($root, (Join-Path $root "bin"))) { if (ViseIn $d) { return $d } }; return $null }
# 1.4.4: VISE for the runner that loads this mods folder, or nothing. Beside the folder; and for a folder a runner loads
# wherever its program is (Vodka's in AppData: the game crashed with VISE's ViceHook beside vodka.exe and ours in there),
# beside that program: the one its launcher starts, or those found on this PC. Some with VISE and some without: asked.
function ViseFor($dir) {
  $parent = Split-Path $dir -Parent
  if ($parent) { $v = ViseAt $parent; if ($v) { return $v } }
  $names = @($own[$dir.ToLowerInvariant()] | Where-Object { $_ })
  if (-not $names.Count) { return $null }
  $exes = $false
  foreach ($r in $spec.runners) {
    if ($names -notcontains $r.name) { continue }
    if (@($r.exes | Where-Object { $_ }).Count) { $exes = $true }
    foreach ($c in @($r.program)) {
      $p = if ($c) { Full (JsonKey $c[0] $c[1]) } else { $null }
      if ($p -and (Test-Path -LiteralPath $p)) {
        if (Test-Path -LiteralPath $p -PathType Leaf) { $p = Split-Path $p -Parent }
        AddProgram $p $r.name
        $v = ViseAt $p; if ($v) { return $v }
      }
    }
  }
  if (-not $exes) { return $null }
  if (-not $script:walked) { Write-Host "  Looking for VISE beside your runner..."; FindRunners }
  $with = @(); $without = @()
  foreach ($p in $script:programs) {
    if ($names -notcontains $p[1]) { continue }
    $v = ViseAt $p[0]; if ($v) { $with += $v } else { $without += $p[0] }
  }
  if (-not $with.Count) { return $null }
  if (-not $without.Count) { return $with[0] }
  Write-Host ""
  Write-Host "  VISE is installed here, and it brings its own ViceHook (two in one game crash it):"
  foreach ($d in $with) { Write-Host "    $d" }
  Write-Host "  This runner is on your PC without VISE too:"
  foreach ($d in @($without | Select-Object -First 5)) { Write-Host "    $d" }
  $yes = Read-Host "  Do you play with the one that has VISE? [Y/N]"
  if ($yes -match '^[Yy]') { return $with[0] }
  return $null
}
# The folders this runner loads that hold a ViceHook.dll besides VISE's own.
function SecondHooks($vise, $dir) {
  $root = if ((Split-Path $vise -Leaf) -eq "bin") { Split-Path $vise -Parent } else { $vise }
  $look = @($dir, (Join-Path $root "mods"), (Join-Path (Join-Path $root "bin") "mods"))
  if (Test-Path -LiteralPath (Join-Path $vise "ViceHook.dll")) { $look += (Join-Path $vise "plugins") }  # else VISE's own is in there
  else { $look = @($look | Where-Object { -not (Same (Full $_) (Full (Join-Path $vise "plugins"))) }) }
  $names = @()
  foreach ($d in @($root, (Join-Path $root "bin"))) {
    foreach ($fi in @(Get-ChildItem -LiteralPath $d -Filter "*.exe" -File)) { $r = RunnerOf $fi.Name; if ($r) { $names += $r.name } }
  }
  foreach ($k in $own.Keys) { if (@($own[$k] | Where-Object { $_ -and $names -contains $_ }).Count) { $look += @($runners.Keys | Where-Object { Same $_ $k }) } }
  $o = @()
  foreach ($d in $look) {
    $f = Full $d
    if ((Test-Path -LiteralPath (Join-Path $f "ViceHook.dll")) -and -not ($o | Where-Object { Same $_ $f })) { $o += $f }
  }
  return $o
}

# Where the game really loaded the menu from last time (the menu writes it down when it starts, since 1.1.1).
$loaded = $null
$lf = Join-Path $state "loaded.txt"
if (Test-Path -LiteralPath $lf) {
  try { $loaded = Full (Split-Path (([IO.File]::ReadAllLines($lf)[0]).Split('|')[0]) -Parent) } catch { }
  if ($loaded -and -not (Test-Path -LiteralPath $loaded -PathType Container)) { $loaded = $null }
}

function Inspect($dir) {
  $i = [ordered]@{ Dir = $dir; VH = $false; Asi = 0; Ours = $false; Runner = ""; Loaded = $false; Exe = $false; Vise = $false }
  $i.VH = Test-Path -LiteralPath (Join-Path $dir "ViceHook.dll")
  $i.Ours = HasMenu $dir
  $i.Asi = @(Get-ChildItem -LiteralPath $dir -Filter "*.asi" -File | Where-Object { $_.Name -notlike "SolaceVI*" -and $_.Name -notlike "OutfitBodyManager*" -and $_.Name -ne "OutfitManager.asi" }).Count
  foreach ($k in $runners.Keys) { if (Same $k $dir) { $i.Runner = $runners[$k] } }
  $i.Loaded = Same $loaded $dir
  $parent = Split-Path $dir -Parent
  if ($parent) { $i.Exe = @(Get-ChildItem -LiteralPath $parent -Filter "*.exe" -File).Count -gt 0 }
  if ($parent) { $i.Vise = [bool](ViseAt $parent) }
  return [pscustomobject]$i
}
function Signs($i) {
  $s = @()
  if ($i.Loaded) { $s += "the game loaded the menu from it last time" }
  if ($i.VH) { $s += "ViceHook.dll is in it" }
  if ($i.Asi -gt 0) { $s += "$($i.Asi) other mod$(if ($i.Asi -ne 1) {'s'}) (.asi)" }
  if ($i.Runner) { $s += "it's $($i.Runner)'s mods folder" }
  if ($i.Vise) { $s += "VISE is installed for this runner (it has its own ViceHook)" }
  return $s
}
function Score($i) { return ([int]$i.Loaded * 100) + ([int]($i.VH -or $i.Vise) * 20) + [math]::Min($i.Asi, 9) + ([int]($i.Runner -ne "") * 1) + [int]$i.Ours }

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
  if ((Test-Path -LiteralPath (Join-Path $dir "install.bat")) -and @($ourNames | Where-Object { Test-Path -LiteralPath (Join-Path $dir "$_.exe") }).Count) {
    return "that's where SolaceVI itself is, not your game's mods folder"
  }
  if ($ourNames -contains (Split-Path $dir -Leaf)) {
    $up = Split-Path $dir -Parent
    if ((HasMenu $up) -or (Test-Path -LiteralPath (Join-Path $up "ViceHook.dll"))) {
      return "that's the menu's own folder inside the mods folder: pick the mods folder around it"
    }
  }
  return ""
}

function Done($dir) {
  $vise = ViseFor $dir
  $second = @()
  if ($vise) {
    $second = @(SecondHooks $vise $dir)
    # VISE's installer moves the menu into VISE's plugins folder and loads it from there: a second copy in the mods
    # folder would leave the old one running.
    $pl = Full (Join-Path $vise "plugins")
    if (-not (Same $pl $dir) -and (HasMenu $pl)) {
      Write-Host "  VISE loads the menu from its plugins folder, so that's where it goes: $pl"
      $dir = $pl
    }
  }
  if ($Out) {
    # In the console's code page, so a folder name with accents reads back whole in install.bat.
    $enc = [Text.Encoding]::GetEncoding([Globalization.CultureInfo]::CurrentCulture.TextInfo.OEMCodePage)
    [IO.File]::WriteAllText($Out, $dir, $enc)
    if ($vise) { [IO.File]::WriteAllText("$Out.vise", $vise, $enc) }
    if ($second.Count) { [IO.File]::WriteAllLines("$Out.second", [string[]]$second, $enc) }
    # For the app: this mods folder has a ViceHook, VISE's.
    $vt = Join-Path $state "vise.txt"
    if ($vise) { New-Item -ItemType Directory -Force -Path $state | Out-Null; [IO.File]::WriteAllText($vt, "$dir|$vise") }
    elseif (Test-Path -LiteralPath $vt) { Remove-Item -LiteralPath $vt -Force }
  }
  exit 0
}

if ($Update -and $loaded) { Done $loaded }

if ($Given) {
  $g = Full $Given
  if ($g -and (Test-Path -LiteralPath $g -PathType Container)) {
    $i = Inspect $g
    if (-not (Signs $i).Count -and -not $i.Ours) {
      $rm = RunnerModsOf $g
      if ($rm) {
        if (-not (Test-Path -LiteralPath $rm[0])) { New-Item -ItemType Directory -Force -Path $rm[0] | Out-Null }
        AddRunner $rm[0] $rm[1]
        $g = Full $rm[0]; $i = Inspect $g
      } elseif (Test-Path -LiteralPath (Join-Path $g "mods") -PathType Container) { $g = Full (Join-Path $g "mods"); $i = Inspect $g }
    }
    $why = Wrong $g
    if ($why) {
      Write-Host "  $g can't be your mods folder: $why."
    } elseif ((Signs $i).Count -or $i.Ours) {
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
if ($spec) { Write-Host "  Looking for your runner's mods folders..."; FindRunners }
$cands = New-Object System.Collections.Generic.List[string]
function Add($p) { $f = Full $p; if ($f -and (Test-Path -LiteralPath $f -PathType Container) -and -not ($cands | Where-Object { Same $_ $f })) { $cands.Add($f) } }
if ($loaded) { Add $loaded }
if ($Extra) { Add (Join-Path $Extra "mods"); if (Test-Path -LiteralPath (Join-Path $Extra "ViceHook.dll")) { Add $Extra } }
$inst = Join-Path $state "installs.txt"
if (Test-Path -LiteralPath $inst) { foreach ($l in [IO.File]::ReadAllLines($inst)) { if ($l.Trim()) { Add ($l.Split('|')[-1]) } } }
try {
  $cfg = Get-Content -Raw -LiteralPath (Join-Path $env:APPDATA "SolaceVI\config.json") | ConvertFrom-Json
  if ($cfg.game_folder) { Add $cfg.game_folder; Add (Join-Path $cfg.game_folder "mods") }
} catch { }
foreach ($k in $runners.Keys) { Add $k }
$found = @($cands | ForEach-Object { Inspect $_ } | Where-Object { (Split-Path $_.Dir -Leaf) -eq "mods" -or $_.VH -or $_.Loaded -or $_.Ours } |
  Sort-Object -Property @{ Expression = { Score $_ }; Descending = $true })
# A runner with a mods folder somewhere (in AppData, or another copy of it) isn't offered a new one.
$haveOne = @($found | ForEach-Object { $_.Runner; $own[$_.Dir.ToLowerInvariant()] } | Where-Object { $_ })
$toMake = @($toMake | Where-Object { $haveOne -notcontains $_[1] } | Select-Object -First 5)

Write-Host ""
Write-Host "$($env:CP)  Step 1 of 3: your mods folder$($env:CR)"  # (install.bat sets the colors, or none)
Write-Host ""
if ($Update) {
  Write-Host "  Before updating, check which mods folder the menu goes in."
  Write-Host ""
}
Write-Host "  Pick the mods folder your runner loads your mods from: the one with"
Write-Host "  ViceHook.dll and your other .asi mods in it. Everything goes in there, and nowhere else."
Write-Host ""
if ($found.Count) {
  Write-Host "  Mods folders on this PC:"
  for ($n = 0; $n -lt $found.Count; $n++) {
    $s = Signs $found[$n]
    $what = if ($s.Count) { ($s -join ", ") } else { "empty: no ViceHook.dll and no mods in it" }
    Write-Host ("   {2}{0}.{3} {1}" -f ($n + 1), $found[$n].Dir, $env:CP, $env:CR)
    Write-Host ("      {0}" -f $what)
  }
  Write-Host ""
}
if ($toMake.Count) {
  Write-Host "  A runner that's here with no mods folder yet. Pick it and the folder is made:"
  for ($n = 0; $n -lt $toMake.Count; $n++) {
    Write-Host ("   {2}{0}.{3} {1}" -f ($found.Count + $n + 1), $toMake[$n][0], $env:CP, $env:CR)
    Write-Host ("      {0} loads mods from here" -f $toMake[$n][1])
  }
  Write-Host ""
}

while ($true) {
  $ask = if ($found.Count + $toMake.Count) { "  Type a number from the list, paste a folder, or just press Enter to choose it in a window: " }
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
  } elseif ($raw -match '^\d+$' -and [int]$raw -gt $found.Count -and [int]$raw -le ($found.Count + $toMake.Count)) {
    $m = $toMake[[int]$raw - $found.Count - 1]
    New-Item -ItemType Directory -Force -Path $m[0] | Out-Null
    AddRunner $m[0] $m[1]
    $pick = $m[0]
  } elseif ($raw -match '^(q|quit|stop|exit)$') {
    exit 1
  } else {
    $pick = Full $raw
  }
  if (-not $pick -or -not (Test-Path -LiteralPath $pick -PathType Container)) { Write-Host "  That folder doesn't exist. Try again."; Write-Host ""; continue }
  # The runner's own folder picked: its mods folder is the one.
  $i = Inspect $pick
  $rm = if (-not (Signs $i).Count -and -not $i.Ours) { RunnerModsOf $pick } else { $null }
  if ($rm) {
    if (-not (Test-Path -LiteralPath $rm[0])) { New-Item -ItemType Directory -Force -Path $rm[0] | Out-Null }
    AddRunner $rm[0] $rm[1]
    $pick = Full $rm[0]
    Write-Host "  That's $($rm[1])'s folder. Using the mods folder it loads: $pick"
    $i = Inspect $pick
  } elseif (-not (Signs $i).Count -and (Test-Path -LiteralPath (Join-Path $pick "mods") -PathType Container)) {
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
