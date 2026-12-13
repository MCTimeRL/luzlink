# Every check that needs no game, after a build (cmake --build build --config Release):
#   powershell -ExecutionPolicy Bypass -File tools\test.ps1
# One line per check, the output of a failed one below it; exit code 1 when any failed.
param([string]$BuildDir = 'build')
$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path (Join-Path $root $BuildDir) 'Release'
$failed = @()

function Invoke-Check([string]$name, [scriptblock]$run) {
    Push-Location $root
    try {
        $out = & $run 2>&1 | Out-String
        $ok = $LASTEXITCODE -eq 0
    } catch {
        $out = $_.ToString()
        $ok = $false
    }
    Pop-Location
    Write-Output ('{0,-6} {1}' -f ($(if ($ok) { 'pass' } else { 'FAIL' }), $name))
    if (-not $ok) { $script:failed += $name; Write-Output $out }
}

# luzlink-core: math, wire format, buffer and playout, the whole path over a pretend line, recordings.
Invoke-Check 'coretest' { & "$bin\coretest.exe" }
# The plugin was built.
Invoke-Check 'LuzLink.asi' { if (-not (Test-Path "$bin\LuzLink.asi")) { throw 'not built' }; $global:LASTEXITCODE = 0 }
# The manifest is valid JSON.
Invoke-Check 'manifest' {
    python -I -c "import json,sys; json.load(open(sys.argv[1], encoding='utf-8'))" (Join-Path $root 'manifests\LuzLink.luz.json')
}

if ($failed.Count) {
    Write-Output "FAILED: $($failed -join ', ')"
    exit 1
}
Write-Output 'all passed'
