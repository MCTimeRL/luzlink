# S12.9: Controlled LuzLink installer with pre-install smoke gate, OV-04 LuzHook.dll sync,
# LuzHook.log FAULT check & automatic rollback on any failure.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File tools\install.ps1 -BuildDir build
#   powershell -ExecutionPolicy Bypass -File tools\install.ps1 -BuildDir build -DryRun
#   powershell -ExecutionPolicy Bypass -File tools\install.ps1 -BuildDir build -SmokeSeconds 10
param(
    [string]$BuildDir = 'build',
    [string]$Mods = $env:LUZ_MODS,
    [string]$LuzHookDll = '',
    [int]$SmokeSeconds = 30,
    [switch]$SkipSmokeTest,
    [switch]$DryRun,
    [switch]$ForceAfterFault
)
$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$buildAbs = if ([IO.Path]::IsPathRooted($BuildDir)) { $BuildDir } else { Join-Path $repo $BuildDir }
if (-not $Mods) { $Mods = Join-Path $env:LOCALAPPDATA 'AmericasLauncher\sources\vodka\target\release\mods' }
if (-not $LuzHookDll) { $LuzHookDll = Join-Path (Split-Path -Parent $repo) 'luzhook\build\Release\LuzHook.dll' }

$asiSrc      = Join-Path $buildAbs 'Release\LuzLink.asi'
$coretestExe = Join-Path $buildAbs 'Release\coretest.exe'
$fakepeerExe = Join-Path $buildAbs 'Release\fakepeer.exe'
$manifestSrc = Join-Path $repo 'manifests\LuzLink.luz.json'

Write-Host "=== LuzLink S12.9 Controlled Installer ===" -ForegroundColor Cyan
Write-Host "BuildDir   : $buildAbs"
Write-Host "Mods target: $Mods"
Write-Host "LuzHook.dll: $LuzHookDll"

foreach ($req in @($asiSrc, $manifestSrc)) {
    if (-not (Test-Path $req)) { throw "Missing required build artifact: $req" }
}

# 1. Pre-install smoke gate (coretest, audit-natives, manifest i18n, 30 s autonomous companion fakepeer).
if (-not $SkipSmokeTest) {
    Write-Host "`n[1/4] Running coretest.exe..." -ForegroundColor Yellow
    if (-not (Test-Path $coretestExe)) { throw "Missing $coretestExe - build Release first." }
    & $coretestExe
    if ($LASTEXITCODE -ne 0) { throw "SMOKE GATE FAILED: coretest.exe exited with $LASTEXITCODE" }

    Write-Host "`n[2/4] Running tools/audit-natives.py & manifest i18n check..." -ForegroundColor Yellow
    Push-Location $repo
    try {
        & python -I tools/audit-natives.py --strict-abi
        if ($LASTEXITCODE -ne 0) { throw "SMOKE GATE FAILED: audit-natives.py exited with $LASTEXITCODE" }
        & python -I -c "import json; m=json.load(open('manifests/LuzLink.luz.json',encoding='utf-8')); de=m.get('i18n',{}).get('de',{}); miss=[k for k in ([m.get('description','')] + [h.get('what','') for h in m.get('hotkeys',[])] + [p.get('title','') for p in m['pages']] + [it.get(f,'') for p in m['pages'] for it in p.get('items',[]) for f in ('label','help')] + [o if isinstance(o,str) else o.get('label','') for p in m['pages'] for it in p.get('items',[]) for o in it.get('options',[])]) if k and k not in de]; assert not miss, f'missing i18n.de: {miss[:5]}'; print('manifest i18n.de OK:', len(de), 'keys, version:', m.get('version'))"
        if ($LASTEXITCODE -ne 0) { throw "SMOKE GATE FAILED: manifest i18n check failed" }
    } finally {
        Pop-Location
    }

    Write-Host "`n[3/4] Running ${SmokeSeconds}s fakepeer autonomous companion UDP smoke test..." -ForegroundColor Yellow
    if (-not (Test-Path $fakepeerExe)) { throw "Missing $fakepeerExe - build Release first." }
    $udpProbe = New-Object System.Net.Sockets.UdpClient 0
    $port = $udpProbe.Client.LocalEndPoint.Port
    $udpProbe.Close()

    $hostOut = Join-Path $env:TEMP "luzlink-smoke-host-$port.log"
    $guestOut = Join-Path $env:TEMP "luzlink-smoke-guest-$port.log"
    $pHost = Start-Process -FilePath $fakepeerExe -ArgumentList @('--listen','--port',"$port",'--scenario','companion_driver','--seconds',"$SmokeSeconds",'--verbose') -PassThru -NoNewWindow -RedirectStandardOutput $hostOut
    $pGuest = Start-Process -FilePath $fakepeerExe -ArgumentList @('--host','127.0.0.1','--port',"$port",'--seconds',"$SmokeSeconds",'--verbose') -PassThru -NoNewWindow -RedirectStandardOutput $guestOut
    # Windows PowerShell 5.1 only keeps ExitCode when the handle was read right after the start.
    $null = $pHost.Handle; $null = $pGuest.Handle
    $timeoutMs = ($SmokeSeconds + 20) * 1000
    if (-not $pHost.WaitForExit($timeoutMs)) { $pHost.Kill(); throw "SMOKE GATE FAILED: host fakepeer timed out" }
    if (-not $pGuest.WaitForExit($timeoutMs)) { $pGuest.Kill(); throw "SMOKE GATE FAILED: companion fakepeer timed out" }
    $gLog = Get-Content $guestOut -Raw -ErrorAction SilentlyContinue
    Remove-Item $hostOut, $guestOut -Force -ErrorAction SilentlyContinue
    if ($pHost.ExitCode -ne 0 -or $pGuest.ExitCode -ne 0) {
        throw "SMOKE GATE FAILED: fakepeer exited host=$($pHost.ExitCode) guest=$($pGuest.ExitCode)"
    }
    if (-not ($gLog -match 'connected with' -and $gLog -match 'companion state=')) {
        throw "SMOKE GATE FAILED: companion fakepeer did not connect or emit companion telemetry"
    }
    Write-Host "  PASS ${SmokeSeconds}s companion smoke test (port $port)" -ForegroundColor Green
}

# 2. Check LuzHook.log for FAULT lines (richtlinien.md §3.4: never blind-reload a running faulted game).
Write-Host "`n[4/4] Checking LuzHook.log & deploying..." -ForegroundColor Yellow
$gameRunning = @(Get-Process -Name 'vodka','game_scarlett_master' -ErrorAction SilentlyContinue).Count -gt 0
$logCandidates = @((Join-Path $Mods 'LuzHook.log'), (Join-Path $Mods 'Luz\LuzHook.log'))
foreach ($logFile in $logCandidates) {
    if (Test-Path $logFile) {
        $faultLines = @(Select-String -Path $logFile -Pattern 'FAULT|script .* faulted' -ErrorAction SilentlyContinue)
        if ($faultLines.Count -gt 0) {
            $lastFault = $faultLines[-1].Line
            if ($gameRunning -and -not $ForceAfterFault) {
                throw "REFUSING BLIND RELOAD: game is running and $logFile contains $($faultLines.Count) FAULT line(s). Last: $lastFault. Close the game or pass -ForceAfterFault after rolling back."
            } else {
                Write-Host "  Note: historical FAULT lines in $logFile ($($faultLines.Count)); game running=$gameRunning -> safe to install fresh build." -ForegroundColor DarkYellow
            }
        } else {
            Write-Host "  LuzHook.log clean (0 FAULT lines): $logFile" -ForegroundColor Green
        }
    }
}

if ($DryRun) {
    Write-Host "`nDryRun complete: smoke gate PASSED, no files copied." -ForegroundColor Cyan
    exit 0
}

if (-not (Test-Path $Mods)) {
    throw "Target mods folder not found: $Mods (pass -Mods or set LUZ_MODS)"
}

$destLuz = Join-Path $Mods 'Luz'
New-Item -ItemType Directory -Force $destLuz | Out-Null

# 3. Backup existing files before modifying anything, with guaranteed automatic rollback on error.
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$backupDir = Join-Path $Mods "_backup-luzlink-$stamp"
New-Item -ItemType Directory -Force $backupDir | Out-Null

$existingAsi  = Join-Path $destLuz 'LuzLink.asi'
$existingMan  = Join-Path $destLuz 'LuzLink.luz.json'
$existingHook = Join-Path $Mods 'LuzHook.dll'
$backedUp = @()

function Save-Backup($src, $relName) {
    if (Test-Path $src) {
        $dst = Join-Path $backupDir $relName
        New-Item -ItemType Directory -Force (Split-Path -Parent $dst) | Out-Null
        Copy-Item $src $dst -Force
        $script:backedUp += ,@($dst, $src)
    }
}

Save-Backup $existingAsi  'Luz\LuzLink.asi'
Save-Backup $existingMan  'Luz\LuzLink.luz.json'
Save-Backup $existingHook 'LuzHook.dll'

try {
    Copy-Item $asiSrc $existingAsi -Force
    Copy-Item $manifestSrc $existingMan -Force

    # Verify LuzLink.asi & manifest SHA-256 post-copy.
    if ((Get-FileHash $asiSrc -Algorithm SHA256).Hash -ne (Get-FileHash $existingAsi -Algorithm SHA256).Hash) {
        throw "SHA-256 mismatch after copying LuzLink.asi"
    }
    if ((Get-FileHash $manifestSrc -Algorithm SHA256).Hash -ne (Get-FileHash $existingMan -Algorithm SHA256).Hash) {
        throw "SHA-256 mismatch after copying LuzLink.luz.json"
    }

    # OV-04: sync fresh LuzHook.dll when available and newer/different.
    $hookUpdated = $false
    if (Test-Path $LuzHookDll) {
        $srcHash = (Get-FileHash $LuzHookDll -Algorithm SHA256).Hash
        $dstHash = if (Test-Path $existingHook) { (Get-FileHash $existingHook -Algorithm SHA256).Hash } else { '' }
        if ($srcHash -ne $dstHash) {
            if ($gameRunning) {
                Write-Host "  WARNING: game is running — skipping LuzHook.dll replace (close game and re-run to update LuzHook.dll)." -ForegroundColor DarkYellow
            } else {
                Copy-Item $LuzHookDll $existingHook -Force
                if ((Get-FileHash $existingHook -Algorithm SHA256).Hash -ne $srcHash) {
                    throw "SHA-256 mismatch after copying LuzHook.dll"
                }
                $hookUpdated = $true
            }
        }
    }

    $asiInfo = Get-Item $existingAsi
    $hookInfo = if (Test-Path $existingHook) { Get-Item $existingHook } else { $null }
    Write-Host "`nINSTALLED SUCCESSFULLY:" -ForegroundColor Green
    Write-Host "  LuzLink.asi      : $($asiInfo.FullName) ($($asiInfo.Length) B)"
    Write-Host "  LuzLink.luz.json : $existingMan"
    if ($hookInfo) {
        $tag = if ($hookUpdated) { 'UPDATED (OV-04)' } else { 'up to date' }
        Write-Host "  LuzHook.dll      : $($hookInfo.FullName) ($($hookInfo.Length) B) [$tag]"
    }
    Write-Host "  Backup           : $backupDir"
} catch {
    Write-Host "`nERROR during install: $($_.Exception.Message)" -ForegroundColor Red
    Write-Host "Rolling back from $backupDir..." -ForegroundColor Yellow
    foreach ($pair in $backedUp) {
        Copy-Item $pair[0] $pair[1] -Force -ErrorAction SilentlyContinue
    }
    Write-Host "Rollback complete." -ForegroundColor Yellow
    exit 1
}
