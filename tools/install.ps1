# Copies LuzLink into VODKA's mods folder (LuzHook must be there already):
#   powershell -ExecutionPolicy Bypass -File tools\install.ps1 [-Mods "<vodka>\target\release\mods"]
# Without -Mods: LUZ_MODS, else the AmericasLauncher VODKA folder (as LuzHook's tools\ingame.ps1).
# While the game runs: copy, then Insert in game reloads the plugins (switch the ghost off with F9 first).
param([string]$Mods = $env:LUZ_MODS)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
if (-not $Mods) { $Mods = Join-Path $env:LOCALAPPDATA 'AmericasLauncher\sources\vodka\target\release\mods' }
if (-not (Test-Path (Join-Path $Mods 'LuzHook.dll'))) { throw "no LuzHook.dll in $Mods (-Mods or LUZ_MODS): install LuzHook first" }
$asi = Join-Path $repo 'build\Release\LuzLink.asi'
if (-not (Test-Path $asi)) { throw 'no build\Release\LuzLink.asi: build first (cmake --build build --config Release)' }
$dest = Join-Path $Mods 'Luz'
New-Item -ItemType Directory -Force $dest | Out-Null
Copy-Item $asi $dest -Force
Copy-Item (Join-Path $repo 'manifests\LuzLink.luz.json') $dest -Force
Write-Output "LuzLink installed in $dest"
