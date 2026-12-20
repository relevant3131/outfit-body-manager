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
  Exit code: 0 installed, 1 not installed (it prints why).
#>
param([string]$ModsFolder = "")
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$api = "https://api.github.com/repos/0x000NULL/vicehook/releases/latest"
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
  if (-not $ModsFolder -or -not (Test-Path -LiteralPath $ModsFolder -PathType Container)) { Write-Host "  No mods folder to put it in. Nothing was installed."; exit 1 }
  $dir = Join-Path $work "vicehook"
  Expand-Archive -LiteralPath $zip -DestinationPath $dir -Force
  $dll = Get-ChildItem -LiteralPath $dir -Recurse -Filter "ViceHook.dll" | Select-Object -First 1
  if (-not $dll) { Write-Host "  The ViceHook download has no ViceHook.dll in it. Nothing was installed."; exit 1 }
  try {
    Copy-Item -LiteralPath $dll.FullName -Destination (Join-Path $ModsFolder "ViceHook.dll") -Force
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
