param([string]$What, [string]$Arg, [int]$Steps = 0)
$ErrorActionPreference = "Continue"
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$jpg = [Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object MimeType -eq "image/jpeg"
$q = New-Object Drawing.Imaging.EncoderParameters 1; $q.Param[0] = New-Object Drawing.Imaging.EncoderParameter ([Drawing.Imaging.Encoder]::Quality, [long]88)
function Shot($n) { $b = New-Object Drawing.Rectangle 0, 0, ([W.U]::GetSystemMetrics(0)), ([W.U]::GetSystemMetrics(1)); $i = New-Object Drawing.Bitmap $b.Width, $b.Height; $g = [Drawing.Graphics]::FromImage($i); $g.CopyFromScreen($b.Location, [Drawing.Point]::Empty, $b.Size); $s = New-Object IO.MemoryStream; $i.Save($s, $jpg, $q); Write-Host "JPG $n $([Convert]::ToBase64String($s.ToArray()))" }
Add-Type -Namespace W -Name U -MemberDefinition '[DllImport("user32.dll")] public static extern bool SystemParametersInfo(uint a, int b, IntPtr c, uint d); [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c); [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y); [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);'
Set-DisplayResolution -Width 1920 -Height 1080 -Force -ErrorAction SilentlyContinue | Out-Null; Start-Sleep 2
if ($Steps) { Write-Host "scaling set: $([W.U]::SystemParametersInfo(0x9F, $Steps, [IntPtr]::Zero, 1))"; Start-Sleep 3 }
[W.U]::SetThreadDpiAwarenessContext([IntPtr](-4)) | Out-Null; [W.U]::SetCursorPos(5, 700) | Out-Null
(New-Object -ComObject Shell.Application).MinimizeAll(); Start-Sleep 2
$sh = New-Object -ComObject WScript.Shell
if ($What -eq "setup") {
  $m = "$env:LOCALAPPDATA\victory\mods"; New-Item -ItemType Directory -Force $m | Out-Null; "x" | Set-Content "$m\ViceHook.dll"
  $p = Start-Process $Arg -PassThru; Start-Sleep 5; Shot "1-folder"
  function Next($k, $n, $wait = 2) { $sh.AppActivate("Setup") | Out-Null; $sh.SendKeys($k); Start-Sleep $wait; Shot $n }
  Next "%n" "2-licence"; $sh.SendKeys("%a"); Start-Sleep 1; Next "%n" "3-info"; Next "%n" "4-where"; Next "%n" "5-tasks"; Next "%n" "6-ready"; Next "%i" "6b-installing" 6; Start-Sleep 25; Shot "7-done"
  $sh.SendKeys("%f"); Start-Sleep 2; Get-Process | Where-Object MainWindowTitle | Format-Table Name, MainWindowTitle
  Get-ChildItem "$env:LOCALAPPDATA\Programs" -Recurse | Select-Object -First 20 FullName
  $u = (Get-ChildItem "$env:LOCALAPPDATA\Programs\*\unins000.exe").FullName; $p = Start-Process $u -PassThru; Start-Sleep 4; Shot "8-uninstall"; $sh.SendKeys("%y"); Start-Sleep 5; Shot "9-uninstalled"; $sh.SendKeys("{ENTER}"); Start-Sleep 2
  $p = Start-Process $Arg -ArgumentList "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART" -PassThru -Wait; Write-Host "silent install: $($p.ExitCode) $(Test-Path $u)"
  $p = Start-Process $u -ArgumentList "/VERYSILENT", "/SUPPRESSMSGBOXES" -PassThru -Wait; Start-Sleep 3; Write-Host "silent uninstall: $($p.ExitCode) $(Test-Path $u)"
} else {
  python try\saves.py
  $p = Start-Process $Arg -PassThru; Start-Sleep 7; Shot "1-home"
  function Key($k, $n) { $sh.SendKeys($k); Start-Sleep 1; if ($n) { Shot $n } }
  Key "{ENTER}" "2-looks"; Key "{DOWN}"; Key "{DOWN}"; Key "{DOWN}"; Key "{ENTER}" "3-look"; Key "{ESC}"; Key "{ESC}"
  Key "{DOWN}"; Key "{RIGHT}"; Key "{RIGHT}"; Key "{RIGHT}"; Key "{ENTER}" "4-settings"; Key "{ESC}"; Key "^f" "5-find"; Key "beach" "6-found"; Key "{ESC}"; Key "{ESC}"
  Set-Clipboard "THEME1-AXjaLcuxCoMwFEbhV5HfNUO0WCRbh5vZyf0S7xBqr1JSUYLv3giu5-NkTJwYLoNDEE1wqL1_0KuDwbJyiOmA6zuDlVXmixuyvn0W_i4_neCa1hok2e-XLFHBrcBpoPyR0scYpBqivnH-AUzwIDpDfXFV"
  $n = Start-Process notepad -PassThru; Start-Sleep 2; $sh.AppActivate("SolaceVI") | Out-Null; Start-Sleep 1; Shot "7-offer"; Key "^v" "8-pasted"
Get-Process SolaceVI | Format-List Name, MainWindowTitle, @{n='MB';e={$_.WorkingSet64/1MB}}, CPU
}
exit 0
