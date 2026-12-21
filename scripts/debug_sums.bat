@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "WORK=%TEMP%\obm-dbg"
if exist "%WORK%" rmdir /s /q "%WORK%"
mkdir "%WORK%"
set "ZIP_NAME=OutfitBodyManager-1.3.1-portable.zip"
curl -fsSL -o "%WORK%\%ZIP_NAME%" "https://github.com/relevant3131/outfit-body-manager/releases/download/v1.3.1/%ZIP_NAME%"
curl -fsSL -o "%WORK%\sums.txt" "https://github.com/relevant3131/outfit-body-manager/releases/download/v1.3.1/OutfitBodyManager-1.3.1-SHA256SUMS.txt"
type "%WORK%\sums.txt"
powershell -NoProfile -NonInteractive -Command "$z=Join-Path $env:WORK $env:ZIP_NAME; $want=$null; foreach ($l in [IO.File]::ReadAllLines((Join-Path $env:WORK 'sums.txt'))) { $p=$l.Trim() -split '\s+',2; if ($p.Count -eq 2 -and $p[1].TrimStart('*') -eq $env:ZIP_NAME) { $want=$p[0] } }; 'want='+$want; 'have='+(Get-FileHash -LiteralPath $z -Algorithm SHA256).Hash; if (-not $want) { exit 2 }; if ((Get-FileHash -LiteralPath $z -Algorithm SHA256).Hash -ne $want.ToUpperInvariant()) { exit 1 }"
echo errorlevel=%errorlevel%
