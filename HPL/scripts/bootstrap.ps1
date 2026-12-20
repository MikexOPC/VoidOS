param(
    [string]$Build = "",
    [string]$Out = "",
    [switch]$Stats,
    [switch]$ForceBootstrap
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $root "build"
$stage1 = Join-Path $buildDir "hplc_stage1.exe"
$stage2 = Join-Path $buildDir "hplc_self.exe"
$stage2Ll = "$stage2.ll"
$stage3Ll = Join-Path $buildDir "hplc_stage3.ll"
$entry = Join-Path $root "self_host\hplc.hpl"

New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

function Run-Bootstrap {
    $runId = [guid]::NewGuid().ToString("N").Substring(0, 8)
    $workDir = Join-Path $buildDir "bootstrap_$runId"
    $tmpStage1 = Join-Path $workDir "hplc_stage1.exe"
    $tmpStage2 = Join-Path $workDir "hplc_stage2.exe"
    $tmpStage2Ll = "$tmpStage2.ll"
    $tmpStage3Ll = Join-Path $workDir "hplc_stage3.ll"
    New-Item -ItemType Directory -Force -Path $workDir | Out-Null

    Write-Host "[Stage 0 -> Stage 1] Compilazione self_host/hplc.hpl con Stage 0 (Rust)..."
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $relBin = Join-Path $root "target\release\hplc.exe"
    $dbgBin = Join-Path $root "target\debug\hplc.exe"
    $stage0Bin = ""
    if ((Test-Path $relBin) -and (Test-Path $dbgBin)) {
        if ((Get-Item $relBin).LastWriteTimeUtc -ge (Get-Item $dbgBin).LastWriteTimeUtc) {
            $stage0Bin = $relBin
        } else {
            $stage0Bin = $dbgBin
        }
    } elseif (Test-Path $relBin) {
        $stage0Bin = $relBin
    } elseif (Test-Path $dbgBin) {
        $stage0Bin = $dbgBin
    }
    Push-Location $root
    try {
        if ($stage0Bin -ne "") {
            & $stage0Bin build $entry -o $tmpStage1
        } else {
            cargo run --offline --quiet -- build $entry -o $tmpStage1
        }
        if ($LASTEXITCODE -ne 0) { throw "Stage 0 -> Stage 1 fallito (exit $LASTEXITCODE)" }

        Write-Host "[Stage 1 -> Stage 2] Compilazione self_host/hplc.hpl con hplc_stage1.exe (HPL)..."
        & $tmpStage1 $entry $tmpStage2
        if ($LASTEXITCODE -ne 0) { throw "Stage 1 -> Stage 2 fallito (exit $LASTEXITCODE)" }

        Write-Host "[Stage 2 -> Stage 3] Verifica fixed-point byte-per-byte..."
        & $tmpStage2 --emit-llvm $entry $tmpStage3Ll
        if ($LASTEXITCODE -ne 0) { throw "Stage 2 -> Stage 3 fallito (exit $LASTEXITCODE)" }

        $h2 = (Get-FileHash -Algorithm SHA256 $tmpStage2Ll).Hash
        $h3 = (Get-FileHash -Algorithm SHA256 $tmpStage3Ll).Hash
        if ($h2 -ne $h3) {
            throw "Fixed-point Stage 3 FALLITO: SHA256 diverso ($h2 vs $h3)"
        }
        Copy-Item -Force $tmpStage2 $stage2
        Copy-Item -Force $tmpStage2Ll $stage2Ll
        Copy-Item -Force $tmpStage3Ll $stage3Ll
        $sw.Stop()
        Write-Host ("OK! Fixed-point Stage 3 verificato (SHA256={0}...) in {1:N2}s" -f $h2.Substring(0, 16), $sw.Elapsed.TotalSeconds)
        Write-Host "Compilatore self-hosted pronto: $stage2"
    } finally {
        Pop-Location
        Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $workDir
    }
}

if ($ForceBootstrap -or -not (Test-Path $stage2) -or $Build -eq "") {
    Run-Bootstrap
}

if ($Build -ne "") {
    if ($Out -eq "") {
        $base = [System.IO.Path]::GetFileNameWithoutExtension($Build)
        $Out = Join-Path $buildDir "$base.exe"
    }
    Push-Location $root
    try {
        $argsList = @()
        if ($Stats) { $argsList += "--stats" }
        $argsList += $Build
        $argsList += $Out
        & $stage2 @argsList
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    } finally {
        Pop-Location
    }
    Write-Host "Compilato con hplc_self.exe -> $Out"
}
