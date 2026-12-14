@echo off
setlocal EnableExtensions
chcp 65001 >nul
title LuzLink v0.19.1 - 1-Klick-Installation (GTA VI Koop)
echo ============================================================
echo   LuzLink v0.19.1 - 1-Klick-Installation (GTA VI 1.0.2.1)
echo ============================================================
echo.

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference='Stop';" ^
  "$root = '%~dp0'.TrimEnd('\');" ^
  "$payloadMods = Join-Path $root 'payload\mods';" ^
  "if (-not (Test-Path (Join-Path $payloadMods 'Luz\LuzLink.asi'))) { throw 'Paket unvollstaendig: payload\mods\Luz\LuzLink.asi fehlt. Bitte zuerst komplett entpacken!'; }" ^
  "$mods = $env:LUZ_MODS;" ^
  "if (-not $mods) { $cand = Join-Path $env:LOCALAPPDATA 'AmericasLauncher\sources\vodka\target\release\mods'; if (Test-Path (Split-Path $cand -Parent)) { $mods = $cand } }" ^
  "if (-not $mods) { $mods = Read-Host 'VODKA mods-Ordner nicht automatisch gefunden. Bitte Pfad zu ...\vodka\target\release\mods eingeben' }" ^
  "if (-not $mods) { throw 'Abbruch: kein Zielordner angegeben.' }" ^
  "New-Item -ItemType Directory -Force (Join-Path $mods 'Luz') | Out-Null;" ^
  "$vodkaRoot = Split-Path $mods -Parent;" ^
  "$exe = Get-ChildItem -Path $vodkaRoot -Filter 'game_scarlett_master.exe' -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1;" ^
  "if ($exe) { $ver = $exe.VersionInfo.FileVersion; Write-Host ('GTA VI Binary gefunden: ' + $exe.FullName + ' (' + $ver + ')'); } else { Write-Host 'Hinweis: GTA VI Build 1794606036 (1.0.2.1) wird im Handshake beim Start automatisch geprueft.' -ForegroundColor Yellow }" ^
  "$stamp = Get-Date -Format 'yyyyMMdd-HHmmss';" ^
  "$bak = Join-Path $mods ('_before-luzhook-' + $stamp);" ^
  "$didBak = $false;" ^
  "foreach ($rel in @('LuzHook.dll','Luz\LuzLink.asi','Luz\LuzLink.luz.json')) { $p = Join-Path $mods $rel; if (Test-Path $p) { $dst = Join-Path $bak $rel; New-Item -ItemType Directory -Force (Split-Path $dst -Parent) | Out-Null; Copy-Item $p $dst -Force; $didBak = $true } }" ^
  "if ($didBak) { Write-Host ('Sicherung angelegt: ' + $bak) -ForegroundColor Green }" ^
  "if (Test-Path (Join-Path $payloadMods 'LuzHook.dll')) { Copy-Item (Join-Path $payloadMods 'LuzHook.dll') (Join-Path $mods 'LuzHook.dll') -Force }" ^
  "Copy-Item (Join-Path $payloadMods 'Luz\LuzLink.asi') (Join-Path $mods 'Luz\LuzLink.asi') -Force;" ^
  "Copy-Item (Join-Path $payloadMods 'Luz\LuzLink.luz.json') (Join-Path $mods 'Luz\LuzLink.luz.json') -Force;" ^
  "Write-Host 'Dateien installiert nach:' $mods -ForegroundColor Green;" ^
  "$ruleName = 'LuzLink Co-op UDP (27314-27340)';" ^
  "$fwCmd = \"if (Get-NetFirewallRule -DisplayName '$ruleName' -ErrorAction SilentlyContinue) { Set-NetFirewallRule -DisplayName '$ruleName' -Direction Inbound -Action Allow -Protocol UDP -LocalPort 27314-27340 -Profile Private,Public -Enabled True | Out-Null } else { New-NetFirewallRule -DisplayName '$ruleName' -Direction Inbound -Action Allow -Protocol UDP -LocalPort 27314-27340 -Profile Private,Public | Out-Null }\";" ^
  "$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator);" ^
  "try { if ($isAdmin) { Invoke-Expression $fwCmd } else { Write-Host 'Trage Windows-Defender-Firewall-Regel (UDP 27314-27340, Privat & Oeffentlich) ein...' -ForegroundColor Yellow; Start-Process powershell -Verb RunAs -Wait -ArgumentList @('-NoProfile','-ExecutionPolicy','Bypass','-Command',$fwCmd) }; Write-Host 'Firewall-Regel aktiv: ' $ruleName -ForegroundColor Green } catch { Write-Host 'Hinweis: Firewall-Regel konnte nicht automatisch gesetzt werden (Admin abgelehnt). Bei Verbindungsproblemen UDP 27314-27340 freigeben.' -ForegroundColor Yellow }" ^
  "Write-Host ''; Write-Host 'FERTIG! GTA VI (Build 1794606036) starten, F4 druecken und per Discord oder LZ-... Einladungscode beitreten.' -ForegroundColor Cyan"

if errorlevel 1 (
    echo.
    echo [FEHLER] Installation abgebrochen.
)
echo.
pause
