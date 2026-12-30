$ErrorActionPreference = "Continue"
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$out = "$PWD\shots"; New-Item -ItemType Directory -Force $out | Out-Null
function Shot($n) { $b = [Windows.Forms.Screen]::PrimaryScreen.Bounds; $i = New-Object Drawing.Bitmap $b.Width, $b.Height; $g = [Drawing.Graphics]::FromImage($i); $g.CopyFromScreen($b.Location, [Drawing.Point]::Empty, $b.Size); $s = New-Object IO.MemoryStream; $i.Save($s, [Drawing.Imaging.ImageFormat]::Png); Write-Host "PNG $n $([Convert]::ToBase64String($s.ToArray()))"; $i.Save("$out\$n.png"); Write-Host "$n $($b.Width)x$($b.Height)" }
Get-Process | Where-Object MainWindowTitle | ForEach-Object { Write-Host $_.Name $_.MainWindowTitle }
(New-Object -ComObject Shell.Application).MinimizeAll(); Start-Sleep 2
$setup = (Get-ChildItem dist -Filter "SolaceVI-*-Setup.exe").FullName
$m0 = "$env:RUNNER_TEMP\shot0\Games\vodka\target\release\mods"; New-Item -ItemType Directory -Force $m0 | Out-Null; Copy-Item dist\SolaceVI\vicehook\ViceHook.dll $m0
$p = Start-Process $setup -PassThru; Start-Sleep 6
$sh = New-Object -ComObject WScript.Shell
$sh.AppActivate("Setup - SolaceVI") | Out-Null; $sh.SendKeys("^a$m0"); Start-Sleep 1
foreach ($i in 1..7) { if ($i -ge 4) { Shot "setup-$i" }; $sh.AppActivate("Setup - SolaceVI") | Out-Null; $sh.SendKeys("%a"); Start-Sleep 1; $sh.SendKeys("%n"); $sh.SendKeys("%i"); Start-Sleep 2; $sh.SendKeys("%y"); Start-Sleep 2 }
Start-Sleep 30; Shot "setup-8"
$sh.SendKeys(" "); Start-Sleep 8; Shot "setup-9"
Get-Process | Where-Object { $_.Path -like "*SolaceVI*Setup*" -or $_.Name -like "SolaceVI*Setup*" } | Stop-Process -Force
Start-Sleep 2
$m = "$env:RUNNER_TEMP\shot\Games\vodka\target\release\mods"; New-Item -ItemType Directory -Force "$m" | Out-Null
$tool = "$env:RUNNER_TEMP\shot\tool"; Copy-Item -Recurse dist\SolaceVI $tool; Copy-Item "$tool\vicehook\ViceHook.dll" $m
foreach ($c in @(@("install", "install.bat"), @("install-mods", "install.bat /mods `"$m`""), @("update", "update.bat"), @("uninstall", "uninstall.bat"))) {
  $w = Start-Process "$env:WINDIR\System32\conhost.exe" -ArgumentList "cmd.exe /d /k cd /d `"$tool`" && $($c[1])" -PassThru
  Start-Sleep $(if ($c[0] -eq "install-mods") { 45 } else { 15 }); Shot $c[0]
  Get-CimInstance Win32_Process -Filter "Name='cmd.exe'" | Where-Object { $_.CommandLine -like "*shot\tool*" } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
  Stop-Process -Id $w.Id -Force -ErrorAction SilentlyContinue; Start-Sleep 2
}
exit 0
