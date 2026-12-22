<#
  Outfit & Body Manager - downloads and installs ViceHook (install.bat runs it when ViceHook isn't installed and the
  player says yes).

  ViceHook (https://github.com/0x000NULL/vicehook, MIT, by Ethan Aldrich) is the script hook that loads the in-game
  menu. This takes its newest release from GitHub: the ViceHook-<version>-windows-x64.zip and the .sha256 file published
  beside it. The zip is checked against that SHA-256 before anything is taken from it; a zip that doesn't match is
  deleted and nothing is installed. Then ViceHook.dll goes into the mods folder the player picked, and only there
  (1.1.3: ViceHook's own installer put it into every runner's mods folder it found, which could be the wrong one). Its
  menu (ViceMenu.asi) isn't installed, since Outfit & Body Manager is the menu. Other mods are left as they are.
  ViceHook's licence goes beside it, and it's in this tool's licenses folder.

  -ModsFolder <folder>   the mods folder to put ViceHook.dll in (the one the player picked)
  -Need <version>        1.3.3: with -CheckOnly, the oldest ViceHook the menu's newest features need (Body Part Sizes
                         needs 0.28.1)
  -CheckOnly             only says whether the ViceHook.dll in -ModsFolder is that new (from the version Windows shows
                         in its Properties; a ViceHook too old to have one counts as older)
  Exit code: 0 installed (or, with -CheckOnly, new enough), 1 not installed (it prints why), 2 (-CheckOnly) older.
  1.3.3: a ViceHook.dll the running game holds can't be overwritten, but it can be renamed: it's moved aside
  (ViceHook-old-*.bak, deleted by the next run) and the new one goes in for the next start of the game.
  -DownloadTo <folder>   1.3.3 (the release build): the newest ViceHook, checked, into that folder (ViceHook.dll, its data
                         files and its licence) for the package to carry; nothing installed
  1.3.3: a package that carries ViceHook (its vicehook folder, beside this script) installs that one, with no download.
#>
param([string]$ModsFolder = "", [string]$Need = "", [switch]$CheckOnly, [string]$DownloadTo = "")
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$api = "https://api.github.com/repos/0x000NULL/vicehook/releases/latest"
if ($CheckOnly) {
  $dllHere = Join-Path $ModsFolder "ViceHook.dll"
  if (-not (Test-Path -LiteralPath $dllHere)) { exit 2 }
  $vi = [Diagnostics.FileVersionInfo]::GetVersionInfo($dllHere)
  $have = [Version]::new([int]$vi.FileMajorPart, [int]$vi.FileMinorPart, [int]$vi.FileBuildPart)
  $want = [Version]$Need
  if ($have -ge $want -and $have.Major + $have.Minor + $have.Build -gt 0) {
    Write-Host "  ViceHook $($have.Major).$($have.Minor).$($have.Build) is in that folder: new enough."
    exit 0
  }
  if ($have.Major + $have.Minor + $have.Build -gt 0) { Write-Host "  ViceHook $($have.Major).$($have.Minor).$($have.Build) is in that folder. The newest features need $Need or newer." }
  else { Write-Host "  The ViceHook in that folder is older than $Need (the newest features need $Need or newer)." }
  exit 2
}
# The ViceHook this package carries (1.3.3), when there is one: put in from there, no download.
$bundle = Join-Path $PSScriptRoot "vicehook"
if (-not $DownloadTo -and (Test-Path -LiteralPath (Join-Path $bundle "ViceHook.dll"))) {
  if (-not $ModsFolder -or -not (Test-Path -LiteralPath $ModsFolder -PathType Container)) { Write-Host "  No mods folder to put it in. Nothing was installed."; exit 1 }
  $src = Join-Path $bundle "ViceHook.dll"
  $vi = [Diagnostics.FileVersionInfo]::GetVersionInfo($src)
  $target = Join-Path $ModsFolder "ViceHook.dll"
  try {
    Get-ChildItem -LiteralPath $ModsFolder -Filter "ViceHook-old-*.bak" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
    try { Copy-Item -LiteralPath $src -Destination $target -Force }
    catch {
      Rename-Item -LiteralPath $target -NewName ("ViceHook-old-" + [Guid]::NewGuid().ToString("N").Substring(0, 8) + ".bak")
      Copy-Item -LiteralPath $src -Destination $target -Force
      Write-Host "  The game is running: the new ViceHook is in, and it loads the next time you start the game."
    }
    foreach ($f in @(Get-ChildItem -LiteralPath $bundle)) {
      if ($f.Name -eq "ViceHook.dll") { continue }
      Copy-Item -LiteralPath $f.FullName -Destination (Join-Path $ModsFolder $f.Name) -Recurse -Force
    }
  } catch {
    Write-Host "  Couldn't put ViceHook.dll into $ModsFolder (is the game running? Close it and try again). Nothing was installed."
    exit 1
  }
  if ((Get-FileHash -LiteralPath $src).Hash -ne (Get-FileHash -LiteralPath $target).Hash) { Write-Host "  ViceHook.dll didn't copy whole. Close the game and try again."; exit 1 }
  Write-Host "  ViceHook $($vi.FileMajorPart).$($vi.FileMinorPart).$($vi.FileBuildPart) (it comes with this download) is installed in $ModsFolder."
  exit 0
}
$work = Join-Path $env:TEMP ("obm-vicehook-" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
try {
  New-Item -ItemType Directory -Force -Path $work | Out-Null
  Write-Host "  Asking GitHub for the newest ViceHook..."
  $rel = Invoke-RestMethod -Uri $api -Headers @{ "User-Agent" = "OutfitBodyManager-installer"; "Accept" = "application/vnd.github+json" }
  $zipA = @($rel.assets | Where-Object { $_.name -match '^ViceHook-[0-9][0-9.]*-windows-x64\.zip$' }) | Select-Object -First 1
  if (-not $zipA) { Write-Host "  ViceHook's newest release ($($rel.tag_name)) has no Windows zip. Nothing was installed."; exit 1 }
  $sumA = @($rel.assets | Where-Object { $_.name -eq ($zipA.name + ".sha256") }) | Select-Object -First 1
  if (-not $sumA) { Write-Host "  $($zipA.name) has no SHA-256 file beside it, so it can't be checked. Nothing was installed."; exit 1 }
  foreach ($a in @($zipA, $sumA)) {
    if ($a.browser_download_url -notmatch '^https://github\.com/0x000NULL/vicehook/releases/download/') {
      Write-Host "  $($a.name) isn't on ViceHook's own GitHub releases. Nothing was installed."; exit 1
    }
  }
  $zip = Join-Path $work $zipA.name
  Write-Host "  Downloading $($zipA.name)..."
  Invoke-WebRequest -Uri $zipA.browser_download_url -OutFile $zip -UseBasicParsing -Headers @{ "User-Agent" = "OutfitBodyManager-installer" }
  $sumText = (Invoke-WebRequest -Uri $sumA.browser_download_url -UseBasicParsing -Headers @{ "User-Agent" = "OutfitBodyManager-installer" }).Content
  if ($sumText -is [byte[]]) { $sumText = [Text.Encoding]::ASCII.GetString($sumText) }
  $want = (([string]$sumText).Trim() -split '\s+')[0].ToLowerInvariant()
  $have = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
  if ($want -notmatch '^[0-9a-f]{64}$' -or $want -ne $have) {
    Write-Host "  The download doesn't match ViceHook's published SHA-256: it was damaged or changed. Nothing was installed."
    exit 1
  }
  Write-Host "  Checked: the download matches ViceHook's SHA-256."
  if ($DownloadTo) { New-Item -ItemType Directory -Force -Path $DownloadTo | Out-Null; $ModsFolder = (Resolve-Path $DownloadTo).Path }
  if (-not $ModsFolder -or -not (Test-Path -LiteralPath $ModsFolder -PathType Container)) { Write-Host "  No mods folder to put it in. Nothing was installed."; exit 1 }
  $dir = Join-Path $work "vicehook"
  Expand-Archive -LiteralPath $zip -DestinationPath $dir -Force
  $dll = Get-ChildItem -LiteralPath $dir -Recurse -Filter "ViceHook.dll" | Select-Object -First 1
  if (-not $dll) { Write-Host "  The ViceHook download has no ViceHook.dll in it. Nothing was installed."; exit 1 }
  try {
    Get-ChildItem -LiteralPath $ModsFolder -Filter "ViceHook-old-*.bak" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
    $target = Join-Path $ModsFolder "ViceHook.dll"
    try { Copy-Item -LiteralPath $dll.FullName -Destination $target -Force }
    catch {
      # the game is running with the old one loaded: renamed aside, the new one goes in for the next start
      Rename-Item -LiteralPath $target -NewName ("ViceHook-old-" + [Guid]::NewGuid().ToString("N").Substring(0, 8) + ".bak")
      Copy-Item -LiteralPath $dll.FullName -Destination $target -Force
      Write-Host "  The game is running: the new ViceHook is in, and it loads the next time you start the game."
    }
    # anything ViceHook keeps beside its DLL (its data files), but not its menu, its installers or its docs
    foreach ($f in @(Get-ChildItem -LiteralPath $dll.DirectoryName)) {
      if ($f.Name -eq "ViceHook.dll" -or $f.Extension -match '^\.(asi|ps1|bat|cmd|md|txt|sha256|zip|lib|h|pdb)$') { continue }
      if ($f.Name -match '^(LICEN[CS]E|README|NOTICE|CHANGELOG|SECURITY|STABILITY)') { continue }
      if ($f.PSIsContainer -and $f.Name -notlike "ViceHook*") { continue }  # its SDK and docs aren't for the game
      Copy-Item -LiteralPath $f.FullName -Destination (Join-Path $ModsFolder $f.Name) -Recurse -Force
    }
  } catch {
    Write-Host "  Couldn't put ViceHook.dll into $ModsFolder (is the game running? Close it and try again). Nothing was installed."
    exit 1
  }
  $lic = Get-ChildItem -LiteralPath $dir -Recurse -File | Where-Object { $_.Name -match '^LICEN[CS]E' } | Select-Object -First 1
  if ($lic) { Copy-Item -LiteralPath $lic.FullName -Destination (Join-Path $ModsFolder "ViceHook-LICENSE.txt") -Force -ErrorAction SilentlyContinue }
  $a = (Get-FileHash -LiteralPath $dll.FullName -Algorithm SHA256).Hash
  $b = (Get-FileHash -LiteralPath (Join-Path $ModsFolder "ViceHook.dll") -Algorithm SHA256).Hash
  if ($a -ne $b) { Write-Host "  ViceHook.dll didn't copy into $ModsFolder whole. Close the game and try again."; exit 1 }
  Write-Host "  ViceHook $($rel.tag_name) is installed in $ModsFolder (ViceHook.dll, with no menu of its own)."
  exit 0
} catch {
  Write-Host "  Couldn't get ViceHook: $($_.Exception.Message)"
  Write-Host "  Nothing was installed."
  exit 1
} finally {
  Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
