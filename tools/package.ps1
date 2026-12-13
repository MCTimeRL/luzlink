# Packages LuzLink release assets in dist\ from a Release build:
#   LuzLink-v<version>-win64.zip   mods\Luz\LuzLink.asi, mods\Luz\LuzLink.luz.json, README, CHANGELOG, LICENSE
#   LuzLink.asi                    standalone plugin binary
#   SHA256SUMS.txt
#   powershell -ExecutionPolicy Bypass -File tools\package.ps1 [-Version 0.12.0-rc.1]
param([string]$Version = '0.12.0-rc.1')
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$asi = Join-Path $repo 'build\Release\LuzLink.asi'
if (-not (Test-Path $asi)) { throw 'Missing build\Release\LuzLink.asi: build Release first.' }

$dist = Join-Path $repo 'dist'
if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
$stage = Join-Path $dist 'stage'
$modDir = Join-Path $stage 'mods\Luz'
New-Item -ItemType Directory -Force $modDir | Out-Null

Copy-Item $asi $modDir
Copy-Item (Join-Path $repo 'manifests\LuzLink.luz.json') $modDir
foreach ($doc in 'README.md', 'CHANGELOG.md', 'LICENSE') {
    $p = Join-Path $repo $doc
    if (Test-Path $p) { Copy-Item $p $stage }
}

$zipPath = Join-Path $dist "LuzLink-v$Version-win64.zip"
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zipPath
Copy-Item $asi $dist
Remove-Item -Recurse -Force $stage

$sums = Get-ChildItem $dist -File | Sort-Object Name | ForEach-Object {
    '{0}  {1}' -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.Name
}
[IO.File]::WriteAllLines((Join-Path $dist 'SHA256SUMS.txt'), [string[]]$sums)
Get-ChildItem $dist -File | ForEach-Object { '{0,-34} {1,10:N0} bytes' -f $_.Name, $_.Length }
