@echo off
setlocal EnableExtensions
chcp 65001 >nul
title LuzLink - Saubere Deinstallation
echo ============================================================
echo   LuzLink - Deinstallation (Spielstaende bleiben geschuetzt)
echo ============================================================
echo.

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference='Stop';" ^
  "$mods = $env:LUZ_MODS;" ^
  "if (-not $mods) { $cand = Join-Path $env:LOCALAPPDATA 'AmericasLauncher\sources\vodka\target\release\mods'; if (Test-Path $cand) { $mods = $cand } }" ^
  "if (-not $mods) { $mods = Read-Host 'Pfad zu ...\vodka\target\release\mods eingeben' }" ^
  "if ($mods) {" ^
  "  foreach ($rel in @('Luz\LuzLink.asi','Luz\LuzLink.luz.json','Luz\LuzLink\discord-launch.ps1','Luz\LuzLink\pending-discord-join.txt')) {" ^
  "    $p = Join-Path $mods $rel; if (Test-Path $p) { Remove-Item $p -Force; Write-Host ('Entfernt: ' + $p) }" ^
  "  }" ^
  "}" ^
  "Get-ChildItem 'HKCU:\Software\Classes' -ErrorAction SilentlyContinue | Where-Object { $_.PSChildName -like 'discord-*' } | ForEach-Object {" ^
  "  $cmd = (Get-ItemProperty ($_.PSPath + '\shell\open\command') -ErrorAction SilentlyContinue).'(default)';" ^
  "  if ($cmd -and $cmd -like '*discord-launch.ps1*') { Remove-Item $_.PSPath -Recurse -Force; Write-Host ('Discord-URI entfernt: ' + $_.PSChildName) }" ^
  "};" ^
  "$ruleName = 'LuzLink Co-op UDP (27314-27340)';" ^
  "$fwCmd = \"Get-NetFirewallRule -DisplayName '$ruleName' -ErrorAction SilentlyContinue | Remove-NetFirewallRule\";" ^
  "try { Start-Process powershell -Verb RunAs -Wait -ArgumentList @('-NoProfile','-ExecutionPolicy','Bypass','-Command',$fwCmd); Write-Host ('Firewall-Regel entfernt: ' + $ruleName) } catch { Write-Host 'Hinweis: Firewall-Regel manuell entfernen falls noetig.' -ForegroundColor Yellow }" ^
  "Write-Host ''; Write-Host 'LuzLink sauber entfernt. Deine Spielstaende und Sicherungen (mods\_before-luzhook-*) blieben unangetastet.' -ForegroundColor Green"

echo.
pause
