# S12.8: Packages the 1-click co-op partner distribution bundle in dist\ from a verified Release build:
#   LuzLink-v<version>-win64.zip   Install/Update/Uninstall-LuzLink.cmd, payload\mods\LuzHook.dll,
#                                  payload\mods\Luz\LuzLink.asi, payload\mods\Luz\LuzLink.luz.json,
#                                  README.md, CHANGELOG.md, LICENSE
#   LuzLink.asi                    standalone plugin binary
#   SHA256SUMS.txt
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File tools\package.ps1 [-Version 0.14.0] [-BuildDir build\s124]
param(
    [string]$Version = '0.14.0',
    [string]$BuildDir = 'build\s124',
    [string]$LuzHookDll = ''
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$buildAbs = if ([IO.Path]::IsPathRooted($BuildDir)) { $BuildDir } else { Join-Path $repo $BuildDir }
$asi = Join-Path $buildAbs 'Release\LuzLink.asi'
if (-not (Test-Path $asi)) {
    $fallbackAsi = Join-Path $repo 'build\Release\LuzLink.asi'
    if (Test-Path $fallbackAsi) { $asi = $fallbackAsi }
    else { throw "Missing $asi (and build\Release\LuzLink.asi): build Release first." }
}
if (-not $LuzHookDll) { $LuzHookDll = Join-Path (Split-Path -Parent $repo) 'luzhook\build\Release\LuzHook.dll' }

$dist = Join-Path $repo 'dist'
if (Test-Path $dist) {
    Move-Item -LiteralPath $dist -Destination (Join-Path $repo ('build\dist-backup-' + [guid]::NewGuid()))
}
$stage = Join-Path $dist 'stage'
$payloadMods = Join-Path $stage 'payload\mods'
$payloadLuz = Join-Path $payloadMods 'Luz'
New-Item -ItemType Directory -Force $payloadLuz | Out-Null

# Plugin & manifest
Copy-Item $asi $payloadLuz -Force
Copy-Item (Join-Path $repo 'manifests\LuzLink.luz.json') $payloadLuz -Force

# Bundled LuzHook.dll (1-click partner install without separate LuzHook download)
if (Test-Path $LuzHookDll) {
    Copy-Item $LuzHookDll $payloadMods -Force
    Write-Host "Bundled LuzHook.dll: $LuzHookDll" -ForegroundColor Green
} else {
    Write-Host "WARNING: LuzHook.dll not found at $LuzHookDll (ZIP will require pre-installed LuzHook)" -ForegroundColor Yellow
}

# 1-click installer / updater / uninstaller scripts (S12.8)
foreach ($cmd in 'Install-LuzLink.cmd', 'Update-LuzLink.cmd', 'Uninstall-LuzLink.cmd') {
    $src = Join-Path $repo "tools\dist\$cmd"
    if (-not (Test-Path $src)) { throw "Missing S12.8 script: $src" }
    Copy-Item $src $stage -Force
}

# The updater extracts mods/ directly and manages LuzHook as a separate dependency.
$component = Join-Path $dist 'component'
New-Item -ItemType Directory -Force (Join-Path $component 'mods') | Out-Null
Copy-Item $payloadLuz (Join-Path $component 'mods') -Recurse
Compress-Archive -Path (Join-Path $component 'mods') -DestinationPath (Join-Path $dist "LuzLink-v$Version-component-win64.zip")
Remove-Item -LiteralPath $component -Recurse -Force
$hookRoot = Join-Path (Split-Path -Parent $repo) 'luzhook'
if (Test-Path $LuzHookDll) {
    Copy-Item (Join-Path $hookRoot 'NOTICE.md') $stage
    Copy-Item (Join-Path $hookRoot 'LICENSE') (Join-Path $stage 'LICENSE-LuzHook.txt')
    Copy-Item (Join-Path $hookRoot 'docs\LICENSE-Minhook.txt') $stage
}
foreach ($doc in 'README.de.md', 'README.md', 'CHANGELOG.md', 'LICENSE') {
    $p = Join-Path $repo $doc
    if (Test-Path $p) { Copy-Item $p $stage -Force }
}

$zipPath = Join-Path $dist "LuzLink-v$Version-win64.zip"
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zipPath
Copy-Item $asi $dist -Force
Remove-Item -Recurse -Force $stage

$sums = Get-ChildItem $dist -File | Sort-Object Name | ForEach-Object {
    '{0}  {1}' -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.Name
}
[IO.File]::WriteAllLines((Join-Path $dist 'SHA256SUMS.txt'), [string[]]$sums)
Get-ChildItem $dist -File | ForEach-Object { '{0,-34} {1,10:N0} bytes' -f $_.Name, $_.Length }
