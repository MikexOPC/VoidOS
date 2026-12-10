param([string]$Module)
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$build = Join-Path $project 'kernel/build/meson-host-tests'
if (!(Test-Path $build)) {
    meson setup $build (Join-Path $project 'test') --vsenv
    if ($LASTEXITCODE) { throw 'Meson host test setup failed' }
}
$suites = @(
    'security_bounds_rust', 'security_entropy_rust', 'security_memory_rust',
    'security_sha256_rust', 'security_hmac_rust', 'security_drbg_rust',
    'security_crc32_rust', 'security_csprng_rust', 'security_random_host'
)
if ($Module) {
    $suites = $suites | Where-Object { $_ -like "*$Module*" }
    if (!$suites) { throw "Unknown security test module: $Module" }
}
meson test -C $build --print-errorlogs @suites
if ($LASTEXITCODE) { throw 'Security host suite failed' }
