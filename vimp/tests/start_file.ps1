# The start file "VI-MP with clothes on.cmd" on a made-up PC: our folders in a temporary place, and a stand-in for vimp.exe that writes
# down what it was started with. Windows only:  powershell -File vimp/tests/start_file.ps1
$ErrorActionPreference = "Stop"
$bad = 0
function Check($what, $ok) { if ($ok) { Write-Host "  ok    $what" } else { Write-Host "  FAIL  $what"; $script:bad++ } }
$root = Join-Path ([IO.Path]::GetTempPath()) ("vimp start (test) " + [Guid]::NewGuid().ToString("N").Substring(0, 6))
$local = "$root\Users\Zoë & co\Local"; $roam = "$root\Users\Zoë & co\Roaming"
$menu = "$roam\ViMP\server\resources\solacevi"
$utf8 = New-Object Text.UTF8Encoding $false
function Put($path, $text) { [IO.Directory]::CreateDirectory((Split-Path $path)) | Out-Null; [IO.File]::WriteAllText($path, $text, $utf8) }
function Read($path) { if (Test-Path -LiteralPath $path) { [IO.File]::ReadAllText($path, $utf8) } else { "" } }
$exe = "$local\Programs\VI-MP\vimp.exe"; [IO.Directory]::CreateDirectory((Split-Path $exe)) | Out-Null
Add-Type -OutputType ConsoleApplication -OutputAssembly "$root\stub.exe" -TypeDefinition 'using System; using System.IO; class P { static void Main() { File.WriteAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "started.txt"), "" + Environment.GetEnvironmentVariable("LARP_TTAS_SPINFIX")); } }'
Copy-Item -LiteralPath "$root\stub.exe" -Destination $exe
$env:LOCALAPPDATA = $local; $env:APPDATA = $roam; $env:USERPROFILE = "$root\Users\Zoë & co"
$cmd = "$root\VI-MP with clothes on.cmd"
Copy-Item -LiteralPath (Join-Path (Split-Path $PSScriptRoot) "VI-MP with clothes on.cmd") -Destination $cmd
$out = "$local\Programs\VI-MP\started.txt"
function Run() {
  if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out }
  $p = Start-Process -FilePath $cmd -WorkingDirectory $root -WindowStyle Hidden -PassThru
  if (-not $p.WaitForExit(30000)) { $p.Kill(); return $false }
  for ($i = 0; $i -lt 50 -and -not (Test-Path -LiteralPath $out); $i++) { Start-Sleep -Milliseconds 100 }
  return (Test-Path -LiteralPath $out)
}
function Look($type, $name, $tail) { '{' + "`n" + '  "type": "' + $type + '", "format": 1, "name": "' + $name + '", "who": "lucia", "outfit": "12510F45", "shape": {"body": {}}, "created": 1700000000' + "`n}" + $tail }

Check "VI:MP opens without our menu there" (Run)
Check "with the speed setting off for it" ((Read $out) -eq "0")
Check "and nothing is made" (-not (Test-Path -LiteralPath "$roam\ViMP"))
Check "the setting isn't kept on the PC" ([Environment]::GetEnvironmentVariable("LARP_TTAS_SPINFIX", "User") -eq $null)

Put "$menu\fxmanifest.lua" "x"
Check "no saves anywhere: VI:MP still opens" (Run)
$m1 = "$local\larp-more-better\mods"; $m2 = "$root\Games (x86)\Runner & Co\mods"
Put "$m1\OutfitBodyManager\library\outfits\beach.json" (Look "outfit" "Beach é" "`n")
Put "$m1\OutfitBodyManager\library\outfits\gym.json" (Look "outfit" "Gym" "")
Put "$m1\OutfitBodyManager\library\outfits\half.json.tmp" "no"
Put "$m1\OutfitBodyManager\library\both\me.json" (Look "both" "Me" "`n")
Check "saves in the usual place are found with no list of installs" ((Run) -and (Read "$menu\story\1-outfits.json").Contains("Beach é") -and (Read "$menu\story\1-outfits.json").Contains('"Gym"'))
Check "characters too, and nothing for a kind with no saves" ((Read "$menu\story\1-both.json").Contains('"Me"') -and -not (Test-Path -LiteralPath "$menu\story\1-bodies.json"))
Check "not a file that's half written" (-not (Read "$menu\story\1-outfits.json").Contains("no{"))

Put "$local\OutfitBodyManager\installs.txt" ("$m1`r`nlarp|run|$m2`r`n")
Put "$m2\OutfitBodyManager\library\bodies\tall.json" (Look "body" "Tall" "`n")
Check "two installs, one written down the old way" ((Run) -and (Read "$menu\story\2-bodies.json").Contains('"Tall"') -and (Read "$menu\story\1-outfits.json").Contains("Beach"))

Move-Item -LiteralPath $m1 -Destination "$m1.vimp-saved"
Remove-Item -LiteralPath "$m1.vimp-saved\OutfitBodyManager\library\outfits\gym.json"
Remove-Item -LiteralPath "$m2\OutfitBodyManager" -Recurse
$before = (Get-ChildItem -LiteralPath $root -Recurse -File | Where-Object { $_.FullName -like "*\library\*" } | ForEach-Object { "$($_.FullName) $($_.Length) $($_.LastWriteTimeUtc.Ticks)" }) -join "`n"
Check "the mods VI:MP set aside" ((Run) -and (Read "$menu\story\1-outfits.json").Contains("Beach é"))
Check "a save that's gone is gone, and so is an install" (-not (Read "$menu\story\1-outfits.json").Contains("Gym") -and -not (Test-Path -LiteralPath "$menu\story\2-bodies.json"))
$after = (Get-ChildItem -LiteralPath $root -Recurse -File | Where-Object { $_.FullName -like "*\library\*" } | ForEach-Object { "$($_.FullName) $($_.Length) $($_.LastWriteTimeUtc.Ticks)" }) -join "`n"
Check "the saves themselves are untouched" ($before -eq $after -and $before.Length -gt 0)

for ($i = 0; $i -lt 1500; $i++) { Put "$m1.vimp-saved\OutfitBodyManager\library\outfits\many-$i.json" (Look "outfit" "Many $i" "`n") }
$t = [Diagnostics.Stopwatch]::StartNew()
$ok = Run
Write-Host "        1,500 more saves: $([int]$t.Elapsed.TotalMilliseconds) ms"
Check "1,500 more saves" ($ok -and ([regex]::Matches((Read "$menu\story\1-outfits.json"), '"type": "outfit"')).Count -eq 1501)
if ($env:OBM_STORY_OUT) { Copy-Item -LiteralPath "$menu\story" -Destination $env:OBM_STORY_OUT -Recurse }

Copy-Item -LiteralPath $exe -Destination "$root\vimp.exe"
Move-Item -LiteralPath $exe -Destination "$exe.off"
$out = "$root\started.txt"
Check "VI:MP somewhere else: this file beside vimp.exe" (Run)
if ($bad) { Write-Host "$bad failed"; exit 1 }
Write-Host "all passed"
