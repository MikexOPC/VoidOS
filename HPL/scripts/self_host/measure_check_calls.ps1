param([ValidateRange(1, 1800)][int]$TimeoutSeconds = 120)

$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -lt 7) { throw 'Richiesto PowerShell 7.' }
. (Join-Path $PSScriptRoot 'process_runner.ps1')
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$compiler = Join-Path $root 'build/hplc_self.exe'
$options = @{ Root = $root; TimeoutSeconds = $TimeoutSeconds }
$output = Join-Path $root "build/measure_$([guid]::NewGuid().ToString('N'))"
$results = [System.Collections.Generic.List[object]]::new()
$null = New-Item -ItemType Directory -Path $output
try {
    foreach ($count in @(100, 1000, 5000)) {
        $source = 'function void prova(int numero) {} int main() { ' + ('prova(1); ' * $count) + 'return 0; }'
        $path = Join-Path $output 'calls.hpl'
        [System.IO.File]::WriteAllText($path, $source)
        $durations = @()
        foreach ($iteration in 1..3) {
            $timer = [System.Diagnostics.Stopwatch]::StartNew()
            $result = Invoke-CheckedProcess $compiler @('check', $path) $options
            $timer.Stop()
            if ($result.ExitCode -ne 0) { throw "Benchmark check fallito: $($result.Stdout)$($result.Stderr)" }
            $durations += $timer.Elapsed.TotalMilliseconds
        }
        $median = ($durations | Sort-Object)[1]
        $results.Add(@{ Calls = $count; SourceBytes = [Text.Encoding]::UTF8.GetByteCount($source); Milliseconds = $durations; MedianMilliseconds = $median })
        Write-Host "$count chiamate: mediana $($median.ToString('F2')) ms"
    }
    $report = @{
        DateUtc = [DateTime]::UtcNow.ToString('o')
        CompilerSha256 = (Get-FileHash -LiteralPath $compiler -Algorithm SHA256).Hash
        Scope = 'Check self-hosted, processo incluso, tre ripetizioni, prima baseline senza confronto storico'
        Results = $results.ToArray()
    }
    $directory = Join-Path $root 'benchmarks/results/self_host'
    $null = New-Item -ItemType Directory -Path $directory -Force
    $destination = Join-Path $directory ([DateTime]::UtcNow.ToString('yyyyMMdd_HHmmss') + '_check_calls.json')
    [IO.File]::WriteAllText($destination, ($report | ConvertTo-Json -Depth 5))
    Write-Host "Risultati: $destination"
} finally {
    $resolvedOutput = [IO.Path]::GetFullPath($output)
    $buildRoot = [IO.Path]::GetFullPath((Join-Path $root 'build')) + [IO.Path]::DirectorySeparatorChar
    if (-not $resolvedOutput.StartsWith($buildRoot, [StringComparison]::OrdinalIgnoreCase)) { throw 'Pulizia esterna a build' }
    Remove-Item -LiteralPath $resolvedOutput -Recurse -Force
}
