<#
  Outfit & Body Manager - downloads and installs ViceHook (install.bat runs it when ViceHook isn't installed and the
  player says yes).

  ViceHook (https://github.com/0x000NULL/vicehook, MIT, by Ethan Aldrich) is the script hook that loads the in-game
  menu. This takes its newest release from GitHub: the ViceHook-<version>-windows-x64.zip and the .sha256 file published
  beside it. The zip is checked against that SHA-256 before anything in it runs; a zip that doesn't match is deleted
  and nothing is installed. Then ViceHook's own installer (install.ps1 in the zip) puts ViceHook into every emulator's
  mods folder it finds, with no menu of its own (-Menu None), since Outfit & Body Manager is the menu. Other mods in
  those folders are left as they are. ViceHook's licence is in the zip and in this tool's licenses folder.

  -ModsFolder <folder>   also install there (a mods folder install.bat was given)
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
  $dir = Join-Path $work "vicehook"
  Expand-Archive -LiteralPath $zip -DestinationPath $dir -Force
  $inst = Get-ChildItem -LiteralPath $dir -Recurse -Filter "install.ps1" | Select-Object -First 1
  if (-not $inst) { Write-Host "  The ViceHook download has no installer in it. Nothing was installed."; exit 1 }
  $argList = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $inst.FullName, "-Menu", "None", "-NoPrompt")
  if ($ModsFolder) { $argList += @("-ModsFolder", $ModsFolder) }
  Write-Host "  Running ViceHook's installer (no menu of its own: Outfit & Body Manager is the menu)..."
  Write-Host ""
  # the call operator passes each argument as one (a folder with spaces or & in its name stays whole)
  Push-Location -LiteralPath $inst.DirectoryName
  try { & powershell.exe @argList; $code = $LASTEXITCODE } finally { Pop-Location }
  Write-Host ""
  if ($code -ne 0) { Write-Host "  ViceHook's installer stopped with an error ($code)."; exit 1 }
  Write-Host "  ViceHook $($rel.tag_name) is installed."
  exit 0
} catch {
  Write-Host "  Couldn't get ViceHook: $($_.Exception.Message)"
  Write-Host "  Nothing was installed."
  exit 1
} finally {
  Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
