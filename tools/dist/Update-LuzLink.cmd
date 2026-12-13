@echo off
setlocal EnableExtensions
chcp 65001 >nul
title LuzLink v0.16.0 - Update (Einstellungen bleiben erhalten)
echo ============================================================
echo   LuzLink v0.16.0 - Update (Einstellungen & Profile bleiben)
echo ============================================================
echo.

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference='Stop';" ^
  "$root = '%~dp0'.TrimEnd('\');" ^
  "$payloadMods = Join-Path $root 'payload\mods';" ^
  "if (-not (Test-Path (Join-Path $payloadMods 'Luz\LuzLink.asi'))) { throw 'Paket unvollstaendig: payload\mods\Luz\LuzLink.asi fehlt.'; }" ^
  "if (@(Get-Process -Name 'game_scarlett_master' -ErrorAction SilentlyContinue).Count -gt 0) { throw 'Bitte zuerst GTA VI schliessen, damit LuzHook.dll und LuzLink.asi sauber aktualisiert werden koennen.' }" ^
  "$mods = $env:LUZ_MODS;" ^
  "if (-not $mods) { $cand = Join-Path $env:LOCALAPPDATA 'AmericasLauncher\sources\vodka\target\release\mods'; if (Test-Path (Split-Path $cand -Parent)) { $mods = $cand } }" ^
  "if (-not $mods) { $mods = Read-Host 'Pfad zu ...\vodka\target\release\mods eingeben' }" ^
  "if (-not $mods) { throw 'Abbruch: kein Zielordner angegeben.' }" ^
  "New-Item -ItemType Directory -Force (Join-Path $mods 'Luz') | Out-Null;" ^
  "$stamp = Get-Date -Format 'yyyyMMdd-HHmmss';" ^
  "$bak = Join-Path $mods ('_before-luzhook-' + $stamp);" ^
  "foreach ($rel in @('LuzHook.dll','Luz\LuzLink.asi','Luz\LuzLink.luz.json')) { $p = Join-Path $mods $rel; if (Test-Path $p) { $dst = Join-Path $bak $rel; New-Item -ItemType Directory -Force (Split-Path $dst -Parent) | Out-Null; Copy-Item $p $dst -Force } }" ^
  "if (Test-Path (Join-Path $payloadMods 'LuzHook.dll')) { Copy-Item (Join-Path $payloadMods 'LuzHook.dll') (Join-Path $mods 'LuzHook.dll') -Force }" ^
  "Copy-Item (Join-Path $payloadMods 'Luz\LuzLink.asi') (Join-Path $mods 'Luz\LuzLink.asi') -Force;" ^
  "Copy-Item (Join-Path $payloadMods 'Luz\LuzLink.luz.json') (Join-Path $mods 'Luz\LuzLink.luz.json') -Force;" ^
  "Write-Host 'Update auf v0.16.0 abgeschlossen! Deine settings\LuzLink.ini und Koop-Profile blieben unberuehrt.' -ForegroundColor Green;" ^
  "Write-Host ('Sicherung: ' + $bak)"

if errorlevel 1 (
    echo.
    echo [FEHLER] Update abgebrochen.
)
echo.
pause
