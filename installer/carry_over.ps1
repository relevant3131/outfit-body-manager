<#
  SolaceVI was called something else before 2.0.0, and so were its files. This brings over what the old folders hold (saves, settings)
  and sets an old in-game menu aside. install.bat runs it.

  The old folders are only read: they stay as they are, as a backup. The in-game menu (menu\src\carry.cpp in the source, which says why
  each step is as it is) and the app (app\carry.py) do the same in the same way, so whichever runs first does it, and it can be stopped or run
  again.

  (nothing)       the app's settings and the installer's own notes
  -Mods <dir>     a mods folder: the menu's saves and settings in it, and the old menu file beside the new one
  -Tool <dir>     the tool's own folder, updated from a version with the old name: its old app file, shortcuts and entry in Windows' list
#>
param([string]$Mods = "", [string]$Tool = "")
$ErrorActionPreference = "Stop"
$old = "OutfitBodyManager"
$new = "SolaceVI"
$list = "carried_over.txt"
$utf8 = New-Object Text.UTF8Encoding($false)

function SameFile($a, $b) {
  $x = New-Object IO.FileInfo($a); $y = New-Object IO.FileInfo($b)
  if ($x.Length -ne $y.Length) { return $false }
  return [Convert]::ToBase64String([IO.File]::ReadAllBytes($a)) -ceq [Convert]::ToBase64String([IO.File]::ReadAllBytes($b))
}

# What's in $from and not brought over yet, copied into $to. -> how many files were copied, how many couldn't be
function Carry($from, $to) {
  if (-not [IO.Directory]::Exists($from)) { return @(0, 0) }
  $lf = Join-Path $to $list
  $lines = @(); if ([IO.File]::Exists($lf)) { $lines = [IO.File]::ReadAllLines($lf) }
  $done = $lines -ccontains "# done"
  $had = New-Object 'System.Collections.Generic.SortedSet[string]' ([StringComparer]::Ordinal)
  foreach ($l in $lines) { if ($l -and -not $l.StartsWith("#")) { [void]$had.Add($l) } }
  $before = $had.Count; $copied = 0; $failed = 0
  $files = @([IO.Directory]::GetFiles($from, "*", [IO.SearchOption]::AllDirectories)); [Array]::Sort($files, [StringComparer]::Ordinal)
  foreach ($f in $files) {
    $rel = $f.Substring($from.Length).TrimStart('\'); $leaf = [IO.Path]::GetFileName($f)
    if ($leaf.EndsWith(".tmp") -or $leaf -eq "snow_feet.starting" -or $leaf -eq $list) { continue }
    $save = $rel.StartsWith("library\")
    if ($had.Contains($rel) -or ($done -and -not $save)) { continue }
    $dest = Join-Path $to $rel; $part = $null
    try {
      [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
      for ($n = 2; $save -and [IO.File]::Exists($dest) -and -not (SameFile $f $dest); $n++) {
        $dest = Join-Path ([IO.Path]::GetDirectoryName((Join-Path $to $rel))) ("{0}-{1}{2}" -f [IO.Path]::GetFileNameWithoutExtension($f), $n, [IO.Path]::GetExtension($f))
      }
      if (-not [IO.File]::Exists($dest)) {
        $part = "$dest.carry.tmp"
        [IO.File]::Copy($f, $part, $true)
        [IO.File]::Move($part, $dest)
        $copied++
      }
      [void]$had.Add($rel)
    } catch {
      if ($part -and [IO.File]::Exists($part)) { try { [IO.File]::Delete($part) } catch { } }
      $failed++
    }
  }
  if ($done -and $had.Count -eq $before) { return @(0, $failed) }
  $text = "# SolaceVI: what was brought over from the folder the mod had under its old name. That folder is your backup.`n" +
          "# Leave this file here: without it, saves you deleted since would come back.`n"
  if ($done -or -not $failed) { $text += "# done`n" }
  foreach ($h in $had) { $text += "$h`n" }
  try {
    [void][IO.Directory]::CreateDirectory($to)
    [IO.File]::WriteAllText("$lf.tmp", $text, $utf8)
    if ([IO.File]::Exists($lf)) { [IO.File]::Replace("$lf.tmp", $lf, [NullString]::Value) } else { [IO.File]::Move("$lf.tmp", $lf) }
  } catch { $failed++ }
  return @($copied, $failed)
}

if ($Tool) {
  $ErrorActionPreference = "SilentlyContinue"
  $Tool = [IO.Path]::GetFullPath($Tool).TrimEnd('\')
  $exe = Join-Path $Tool "$new.exe"
  if (-not [IO.File]::Exists($exe)) { exit 0 }
  $sh = New-Object -ComObject WScript.Shell
  function Shortcut($lnk, $target) {
    [void][IO.Directory]::CreateDirectory((Split-Path $lnk))
    $s = $sh.CreateShortcut($lnk); $s.TargetPath = $target; $s.WorkingDirectory = $Tool; $s.Save()
  }
  $desk = [Environment]::GetFolderPath('Desktop'); $menu = [Environment]::GetFolderPath('Programs')
  foreach ($d in @($desk, $menu)) {
    foreach ($n in @("Outfit and Body Manager.lnk", "Outfit & Body Manager.lnk")) {
      $was = Join-Path $d $n
      if (Test-Path -LiteralPath $was) { Shortcut (Join-Path $d "$new.lnk") $exe; Remove-Item -LiteralPath $was -Force }
    }
  }
  $group = Join-Path $menu "Outfit & Body Manager"  # Setup.exe's
  if (Test-Path -LiteralPath $group) {
    $to = Join-Path $menu $new
    Shortcut (Join-Path $to "$new.lnk") $exe
    Shortcut (Join-Path $to "Update $new.lnk") (Join-Path $Tool "update.bat")
    Shortcut (Join-Path $to "Install into the game again.lnk") (Join-Path $Tool "install.bat")
    foreach ($n in @("Outfit & Body Manager.lnk", "Update Outfit & Body Manager.lnk", "Install into the game again.lnk")) { Remove-Item -LiteralPath (Join-Path $group $n) -Force }
    if (-not @(Get-ChildItem -LiteralPath $group -Force).Count) { Remove-Item -LiteralPath $group -Force }
  }
  $entry = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{7C1E9B52-3F0A-4C1B-9E55-0B8F0D6A2E31}_is1"
  if (Test-Path -LiteralPath $entry) {
    $at = (Get-ItemProperty -LiteralPath $entry).InstallLocation
    if ($at -and ($at.TrimEnd('\') -eq $Tool)) {
      Set-ItemProperty -LiteralPath $entry -Name DisplayName -Value $new
      Set-ItemProperty -LiteralPath $entry -Name DisplayIcon -Value $exe
      $v = Join-Path $Tool "version.txt"
      if ([IO.File]::Exists($v)) { Set-ItemProperty -LiteralPath $entry -Name DisplayVersion -Value ([IO.File]::ReadAllText($v).Trim()) }
    }
  }
  foreach ($n in @("$old.exe", "$old.asi", "licenses\$old-LICENSE.txt")) { Remove-Item -LiteralPath (Join-Path $Tool $n) -Force }
  exit 0
}

if (-not $Mods) {
  foreach ($base in @($env:APPDATA, $env:LOCALAPPDATA)) { if ($base) { [void](Carry (Join-Path $base $old) (Join-Path $base $new)) } }
  exit 0
}

$Mods = [IO.Path]::GetFullPath($Mods).TrimEnd('\')
$r = Carry (Join-Path $Mods $old) (Join-Path $Mods $new)
if ($r[0]) { Write-Host "  Brought over $($r[0]) of your saves and settings. The old folder stays as a backup: $(Join-Path $Mods $old)" }
if ($r[1]) { Write-Host "  $($r[1]) of them couldn't be copied yet. They're still in the old folder: close the game and the app, then run install.bat again." }
$asi = Join-Path $Mods "$old.asi"
if ([IO.File]::Exists($asi)) {
  # renamed, not deleted: a running game still has it open. Nothing loads a .bak, and the next install clears it.
  try { [IO.File]::Move($asi, (Join-Path $Mods ("$new-old-{0}.bak" -f [DateTime]::UtcNow.Ticks))) ; Write-Host "  Your old menu file was taken out, so there's only one menu in the game." }
  catch { Write-Host "  !! Your old menu file is still there: $asi"; Write-Host "  !! Close the game and delete it, or you'd have two menus at once." }
}
exit 0
